#include "Loom/Transforms/Passes.h"

#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/Builders.h"

#include <algorithm>
#include <cstdint>
#include <memory>

namespace mlir::loom {

#define GEN_PASS_DEF_LOOMPIPELINECOSTMODELPASS
#include "Loom/Transforms/Passes.h.inc"

namespace {

struct LoomPipelineCostModelPass
    : impl::LoomPipelineCostModelPassBase<LoomPipelineCostModelPass> {
  using LoomPipelineCostModelPassBase::LoomPipelineCostModelPassBase;

  void runOnOperation() override {
    func::FuncOp function = getOperation();
    int64_t totalBaseline = 0;
    int64_t totalPipelined = 0;
    int64_t pipelineCount = 0;

    function.walk([&](scf::ForOp loop) {
      if (!loop->hasAttr("loom.pipeline"))
        return;

      auto tiles = loop->getAttrOfType<IntegerAttr>("loom.pipeline.tiles");
      auto copy = loop->getAttrOfType<IntegerAttr>("loom.pipeline.copy_cycles");
      auto compute =
          loop->getAttrOfType<IntegerAttr>("loom.pipeline.compute_cycles");
      if (!tiles || !copy || !compute)
        return;

      int64_t tileCount = tiles.getInt();
      int64_t copyCycles = copy.getInt();
      int64_t computeCycles = compute.getInt();
      int64_t baseline = tileCount * (copyCycles + computeCycles);
      int64_t pipelined =
          copyCycles + (tileCount - 1) * std::max(copyCycles, computeCycles) +
          computeCycles;

      OpBuilder builder(loop);
      loop->setAttr("loom.cost.baseline_cycles",
                    builder.getI64IntegerAttr(baseline));
      loop->setAttr("loom.cost.pipelined_cycles",
                    builder.getI64IntegerAttr(pipelined));

      totalBaseline += baseline;
      totalPipelined += pipelined;
      ++pipelineCount;
    });

    if (pipelineCount == 0)
      return;

    OpBuilder builder(function);
    function->setAttr("loom.cost.baseline_cycles",
                      builder.getI64IntegerAttr(totalBaseline));
    function->setAttr("loom.cost.pipelined_cycles",
                      builder.getI64IntegerAttr(totalPipelined));
    function->setAttr(
        "loom.cost.estimated_speedup",
        builder.getF64FloatAttr(static_cast<double>(totalBaseline) /
                                static_cast<double>(totalPipelined)));
    function->setAttr("loom.cost.pipeline_count",
                      builder.getI64IntegerAttr(pipelineCount));
  }
};

} // namespace

std::unique_ptr<Pass> createLoomPipelineCostModelPass() {
  return std::make_unique<LoomPipelineCostModelPass>();
}

} // namespace mlir::loom
