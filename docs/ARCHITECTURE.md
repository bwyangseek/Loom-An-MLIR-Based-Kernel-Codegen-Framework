# Loom Double Buffering 设计

## 1. 目标

Loom 解决的是 tiled kernel 中常见的两阶段流水问题：

1. 把下一块数据搬入片上或局部 scratch buffer；
2. 对当前 scratch tile 做计算。

单 buffer 的数据依赖迫使 copy 和 compute 串行。增加第二块 buffer 后，计算读取
当前 buffer，搬运写入另一块 buffer，两阶段便可以并行。

## 2. 编译流水

```text
Loom input IR
  │  loom.copy + loom.compute + loom.double_buffer
  ▼
DoubleBuffer Pass
  │  prologue + ping/pong + predicated copy_async + await
  ▼
Pipelined Loom IR
  │
  ├── PipelineCostModel Pass ──► IR cycle attributes
  │
  └── FileCheck tests ─────────► structural correctness
```

CPU benchmark 是独立的可执行语义实验：它用两块真实数组和异步 copy 线程复现同一
调度，并将流水输出与顺序输出逐元素比较。

## 3. Pass 算法

### 3.1 匹配

Pass 只处理显式带 `loom.double_buffer` 标记的 `scf.for`。匹配阶段验证：

- 静态循环边界和至少两个 tile；
- 一个以归纳变量为 tile index 的 `loom.copy`；
- `memref.alloc` 创建的静态一维 scratch；
- 至少一个位于 copy 后的 `loom.compute`；
- 所有 compute 都消费同一个 scratch，且循环体没有其他操作。

严格匹配的价值是 failure mode 明确。调用者不会因为 Pass 静默跳过而误以为已经
完成优化。

### 3.2 Prologue

在循环前分配 pong buffer，并把 tile 0 异步搬入原始 ping buffer：

```text
pong = alloc
t0 = copy_async(source, ping, tile=0, predicate=true)
await(t0)
```

等待之后进入循环，保证第一个计算 tile 已经 ready。

### 3.3 Steady state

归纳变量奇偶性决定当前 buffer：

```text
even tile: current=ping, next=pong
odd tile:  current=pong, next=ping
```

随后发射下一 tile 的 predicated copy。最后一次迭代时 `tile + 1 < N` 为 false，
异步操作只返回已完成 token，不越界访问。

等待位于 compute 之后。因此如果 copy engine 与 compute engine 相互独立，下一
tile 的搬运延迟可以被当前 tile 的计算覆盖。

### 3.4 Epilogue

最后一次计算后等待 predicated token，然后退出循环并释放 pong buffer。原始 ping
buffer 仍由原程序释放，所有额外资源都有显式生命周期。

## 4. 正确性不变量

- compute 在第 `i` 次迭代读取 `i % 2` 对应的 buffer；
- next copy 写入 `(i + 1) % 2` 对应的 buffer；
- 同一次迭代的 copy 与 compute 不访问同一 scratch；
- 下一次迭代开始前已等待 next copy；
- 最后一次迭代不读取 source 的第 `N` 个 tile；
- 新增 buffer 在循环前分配、循环后释放。

测试覆盖成功变换、无标记不变、非法循环拒绝，以及 CPU 调度的逐元素一致性。

## 5. 性能模型

顺序调度每个 tile 都支付 `copy + compute`。双缓冲调度支付一次 prologue copy、
`N-1` 个稳态 stage，以及最后一次 compute：

```text
T_seq  = N(C + M)
T_pipe = C + (N - 1)max(C, M) + M
```

实际硬件上还会受到 DMA 启动开销、内存带宽竞争、同步成本、tile 大小和资源占用
影响。因此 Loom 把结果命名为 estimated speedup，并保留 CPU native 模式供实测。

## 6. 可以继续扩展的方向

1. 支持动态 upper bound，用运行时谓词替代静态 trip count 限制；
2. 支持完美嵌套循环，把多维归纳变量线性化后计算 ping/pong；
3. 通过 MemoryEffectOpInterface 检查别名和读写冲突；
4. 根据成本模型自动决定是否应用变换；
5. 将 `loom.copy_async/await` lowering 到具体 async runtime 或 DMA API；
6. 接入真实 kernel，采集搬运/计算时间并反向标注成本。
