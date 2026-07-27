<div align="center">

# Loom

**A minimal MLIR double-buffering pipeline prototype for tiled kernels**

把串行的 `copy → compute` 循环改写为可重叠的 ping-pong 软件流水。

![MLIR](https://img.shields.io/badge/MLIR-19.1.7-5C4EE5?style=flat-square)
![C++](https://img.shields.io/badge/C%2B%2B-17-00599C?style=flat-square)
![CMake](https://img.shields.io/badge/build-CMake-064F8C?style=flat-square)
![Tests](https://img.shields.io/badge/tests-4%2F4%20passing-2EA44F?style=flat-square)
![License](https://img.shields.io/badge/license-MIT-blue?style=flat-square)

[快速运行](#快速运行) · [变换效果](#double-buffer-变换) ·
[实验结果](#实验结果) · [设计文档](docs/ARCHITECTURE.md) ·
[简历表述](docs/RESUME.md)

</div>

---

## 项目简介

Loom 是一个独立、可运行的 MLIR Double Buffering 原型，聚焦 tiled kernel 中的
数据搬运与计算重叠问题：

```text
单 Buffer：Copy(tile i) → Compute(tile i) → Copy(tile i+1) → ...
双 Buffer：Compute(tile i, ping) ∥ Copy(tile i+1, pong)
```

项目提供了从 IR 定义、合法性检查、Double Buffering 变换、成本估算到可执行
调度实验的最小闭环。

| 能力 | 当前状态 |
|---|---|
| 独立 `loom-opt` 驱动 | ✅ |
| Loom Dialect / TableGen | ✅ |
| Double Buffering Pass | ✅ |
| 静态合法性检查与错误诊断 | ✅ |
| 参数化 Pipeline Cost Model | ✅ |
| FileCheck / CTest 回归测试 | ✅ 4/4 |
| C++ 双缓冲调度实验 | ✅ `max_error=0` |
| 具体 DMA/runtime lowering | 🚧 Roadmap |

## 系统概览

```mermaid
flowchart LR
    A["Input MLIR<br/>loom.copy + loom.compute"]
    B{"Legality Check"}
    C["DoubleBuffer Pass"]
    D["Pipelined Loom IR<br/>ping/pong + async copy + await"]
    E["Pipeline Cost Model<br/>estimated latency"]
    F["FileCheck / CTest<br/>IR structure"]
    G["Explicit Diagnostic"]
    H["C++ Scheduler Model"]
    I["Baseline vs Pipeline<br/>correctness + timing"]

    A --> B
    B -->|valid| C
    B -->|invalid| G
    C --> D
    D --> E
    D --> F
    H --> I
```

> C++ Scheduler Model 复现相同的双缓冲调度，用于验证数值正确性和重叠条件；
> 它目前不直接执行变换后的 MLIR。

## Double Buffer 变换

### 调度前后

```mermaid
flowchart TB
    subgraph Before["Before · Single Buffer"]
        direction LR
        B0["Copy 0"] --> B1["Compute 0"] --> B2["Copy 1"] --> B3["Compute 1"]
        B3 --> B4["Copy 2"] --> B5["Compute 2"]
    end

    subgraph After["After · Double Buffer Pipeline"]
        direction LR
        A0["Prologue<br/>Copy 0 → Ping"]
        A1["Stage 0<br/>Compute 0 (Ping)<br/>∥<br/>Copy 1 → Pong"]
        A2["Stage 1<br/>Compute 1 (Pong)<br/>∥<br/>Copy 2 → Ping"]
        A3["Epilogue<br/>Compute 2"]
        A0 --> A1 --> A2 --> A3
    end
```

| Tile | Compute 读取 | 下一次 Copy 写入 |
|---:|---|---|
| 0 | Ping | Pong |
| 1 | Pong | Ping |
| 2 | Ping | Pong |
| 3 | Pong | Ping |

### Before

```mlir
scf.for %tile = %c0 to %c16 step %c1 {
  "loom.copy"(%source, %scratch, %tile) {
    cycles = 80 : i64,
    tile_size = 256 : i64
  } : (memref<4096xf32>, memref<256xf32>, index) -> ()

  "loom.compute"(%scratch) {
    cycles = 120 : i64
  } : (memref<256xf32>) -> ()
}
```

### After

```mlir
%pong = memref.alloc() : memref<256xf32>

// Prologue: tile 0 → ping
%first = "loom.copy_async"(%source, %ping, %c0, %true)
"loom.await"(%first)

scf.for %tile = %c0 to %c16 step %c1 {
  %current = "loom.select_buffer"(%even, %ping, %pong)
  %next = "loom.select_buffer"(%even, %pong, %ping)

  // Last iteration is disabled by the predicate.
  %token = "loom.copy_async"(%source, %next, %next_tile, %has_next)
  "loom.compute"(%current)
  "loom.await"(%token)
}

memref.dealloc %pong : memref<256xf32>
```

Pass 生成的关键结构包括：

- 循环前分配第二块 scratch buffer；
- prologue 预取第 0 个 tile；
- 根据 tile 奇偶选择 ping/pong；
- 通过 `next_tile < upper_bound` 防止最后一次搬运越界；
- 在 compute 之后等待下一 tile 搬运完成；
- 循环结束后释放新增 buffer。

完整输入示例见
[`examples/tiled-kernel.mlir`](examples/tiled-kernel.mlir)，核心实现见
[`lib/Transforms/DoubleBuffer.cpp`](lib/Transforms/DoubleBuffer.cpp)。

## 实验结果

### 1. 分析模型

对 `N` 个 tile、搬运代价 `C` 和计算代价 `M`：

```text
Tbaseline = N × (C + M)
Tpipeline = C + (N - 1) × max(C, M) + M
Speedup   = Tbaseline / Tpipeline
```

示例参数为 `N=16、C=80、M=120`：

```text
Baseline  3200 |████████████████████████████████|
Pipeline  2000 |████████████████████            |
Estimated speedup: 1.60×
```

| 指标 | 数值 | 性质 |
|---|---:|---|
| Baseline latency | 3200 | 分析模型估算 |
| Pipeline latency | 2000 | 分析模型估算 |
| Estimated speedup | 1.60× | 理想双引擎重叠上限 |

> `cycles=80/120` 是示例 IR 提供的阶段代价，不是具体硬件的 profiling 数据。

### 2. 可执行调度实验

默认模式使用可控延迟模拟相互独立的 copy/compute engine。一次代表性运行：

```text
Synthetic independent-engine model

Baseline      43.029 ms |████████████████████████████████|
DoubleBuffer  23.305 ms |█████████████████               |

Speedup      = 1.846×
Max error    = 0.000
Verification = PASS
```

关闭模拟延迟后的 native CPU 实验：

| 模式 | Baseline | Double Buffer | Speedup |
|---|---:|---:|---:|
| Synthetic engine latency | 43.029 ms | 23.305 ms | 1.846× |
| Native CPU，3 次代表性运行 | 41.988–45.630 ms | 42.192–42.808 ms | 0.981–1.070× |

Native CPU 没有稳定加速，因为 `memcpy` 和 compute 线程竞争同一组 CPU 与内存带宽。
这个结果说明 Double Buffering 的收益依赖相对独立的搬运与计算引擎，而不是任意
并发都能获得加速。

## 快速运行

### 环境

当前版本已在以下环境验证：

- macOS arm64
- LLVM/MLIR 19.1.7
- CMake 4.x
- Ninja
- C++17

安装依赖：

```bash
brew install cmake ninja llvm@19
```

### 构建

```bash
cd Loom
./scripts/build.sh
```

也可以手动指定 LLVM 安装位置：

```bash
LOOM_LLVM_PREFIX=/path/to/llvm ./scripts/build.sh
```

### 一键演示

```bash
./scripts/demo.sh
```

演示会依次输出：

1. Double Buffering Pass 变换后的 MLIR；
2. 成本模型生成的 function/loop attributes；
3. C++ 双缓冲实验的时间与正确性结果。

### 单独运行 Pass

```bash
./build/bin/loom-opt examples/tiled-kernel.mlir \
  --loom-double-buffer \
  --loom-pipeline-cost-model
```

### 运行测试

```bash
cmake --build build --target check-loom
```

预期结果：

```text
loom-double-buffer-benchmark               Passed
loom-double-buffer-ir                      Passed
loom-double-buffer-no-marker               Passed
loom-double-buffer-rejects-invalid-loop    Passed

100% tests passed, 0 tests failed
```

### 运行 Benchmark

合成独立引擎模式：

```bash
./build/benchmark/loom-double-buffer-bench
```

Native CPU 模式：

```bash
./build/benchmark/loom-double-buffer-bench --native \
  --tiles 32 \
  --elements 262144 \
  --rounds 16
```

## Loom Dialect

| Operation | 语义 |
|---|---|
| `loom.copy` | 同步搬运一个 source tile 到 scratch |
| `loom.copy_async` | 带谓词的异步 tile 搬运，返回 `!async.token` |
| `loom.await` | 等待异步搬运 token |
| `loom.select_buffer` | 根据 tile 奇偶选择 ping/pong buffer |
| `loom.compute` | 消费一个 scratch tile 的抽象计算阶段 |

`tile_size` 由 verifier 检查是否与 scratch buffer 元素数量一致；`cycles` 为成本模型
提供阶段代价。

## 合法性约束

带 `{loom.double_buffer}` 标记的循环必须满足：

- `scf.for` 使用常量边界 `[0, N, 1]`，且 `N >= 2`；
- 没有 `iter_args`；
- 循环体恰好包含一个 `loom.copy`；
- copy 的 tile index 是循环归纳变量；
- scratch buffer 来自 `memref.alloc`；
- copy 后存在一个或多个消费同一 scratch 的 `loom.compute`；
- 除 terminator 外，循环体没有其他操作。

不满足条件的带标记循环会报告明确错误，不会静默跳过或生成不安全的 IR。

## 项目结构

```text
Loom/
├── include/Loom/
│   ├── Dialect/Loom/IR/       # TableGen dialect / operation definitions
│   └── Transforms/            # Pass declarations
├── lib/
│   ├── Dialect/Loom/IR/       # Dialect implementation and verifiers
│   └── Transforms/
│       ├── DoubleBuffer.cpp
│       └── PipelineCostModel.cpp
├── tools/loom-opt/             # Standalone optimizer driver
├── examples/                   # Input MLIR examples
├── test/                       # FileCheck / CTest regression tests
├── benchmark/                  # Executable double-buffer scheduler model
├── scripts/                    # Build and demo scripts
└── docs/                       # Architecture and resume notes
```

## 项目边界

Loom 当前是编译变换和实验验证原型，不是完整硬件后端：

- `loom.copy_async` 尚未 lowering 到具体 DMA/runtime API；
- 成本模型使用 IR 标注的阶段代价，没有自动 profiling；
- C++ 实验验证相同调度，但不直接执行变换后的 MLIR；
- Pass 当前只处理单层、静态 trip count 的标准 tile 循环。

这些限制是显式设计边界，也构成后续演进路线。

## Roadmap

- [ ] 支持动态 upper bound
- [ ] 支持完美嵌套循环与多维 tile index
- [ ] 基于 MemoryEffectOpInterface 的依赖与别名检查
- [ ] 根据成本模型自动决定是否应用变换
- [ ] 将 `loom.copy_async/await` lowering 到具体 async runtime
- [ ] 接入真实 kernel 与硬件 profiling

## 文档

- [架构与正确性设计](docs/ARCHITECTURE.md)
- [简历与面试表述](docs/RESUME.md)

## License

Loom 使用 [MIT License](LICENSE)。

