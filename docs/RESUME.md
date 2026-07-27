# 简历与面试表述

## 推荐项目名

**Loom：基于 MLIR 的 Kernel Double Buffering 流水优化**

## 简历三行版

- 基于 MLIR/TableGen 设计 Loom 中间表示与 `loom-opt` 驱动，实现面向 tiled
  kernel 的 Double Buffering Pass，将串行 copy/compute 循环重写为
  prologue、ping-pong buffer 选择、predicated async copy 与同步点组成的软件流水。
- 建立两阶段 pipeline 成本模型，在 16-tile 示例中将估算周期从 3200 降至
  2000，对应理想重叠上限 1.60×；对不满足静态边界、buffer 来源和数据流约束的
  循环进行显式诊断。
- 构建 FileCheck/CTest IR 回归测试与 C++ 双缓冲微基准，通过顺序/流水结果逐元素
  对比验证正确性，并支持 synthetic 与 native 两种性能实验模式。

## 一句话版

实现了一个可独立运行的 MLIR Double Buffering 优化原型，让下一 tile 的异步搬运
与当前 tile 计算重叠，并用 IR 测试、分析成本模型和 CPU 微基准形成验证闭环。

## 面试时两分钟讲法

“这个工作的核心问题是 tiled kernel 每一轮都要先搬数据再计算，单 buffer 会造成
两阶段串行。我实现了一个 MLIR Pass，识别显式标记且满足数据流约束的 `scf.for`，
在循环前预取首 tile，再分配第二块 scratch。循环里根据 tile 奇偶选择当前和下一
buffer，先发射带边界谓词的异步 copy，再执行当前 tile 的 compute，最后等待 copy，
所以具备独立 copy/compute 引擎时可以形成重叠。

工程上我没有只看 Pass 是否执行成功，而是补了三层验证：FileCheck 检查 IR 结构，
成本模型量化理论收益，CPU 微基准用两块真实 buffer 验证调度和结果一致性。当前
原型对循环形态有明确限制，也没有假装已经接入某个硬件 DMA；下一步会做动态边界、
依赖分析和具体 runtime lowering。”

## 可以展开追问的技术点

- 为什么需要 prologue，以及最后一个 tile 如何防止越界；
- ping/pong 的奇偶映射和 buffer 生命周期；
- 为什么 `await` 放在 compute 后面才能形成重叠；
- 成本公式为什么是 `C + (N-1)max(C,M) + M`；
- 静态匹配约束如何保护正确性；
- IR 结构测试和性能测试分别证明什么、不能证明什么；
- 抽象 async op 如何继续 lowering 到硬件 DMA/runtime。

## 表述边界

建议使用“估算 1.60×”“合成双引擎模型”“验证软件流水调度”这些准确表述。除非已经
接入真实设备并完成 profiling，不要写成“真实加速器达到 1.60×”或“完成端到端
kernel codegen”。把边界讲清楚反而能体现对编译器性能评估的理解。
