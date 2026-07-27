#include "Loom/Transforms/Passes.h"

#include "Loom/Dialect/Loom/IR/LoomDialect.h"
#include "Loom/Dialect/Loom/IR/LoomOps.h"
#include "mlir/Dialect/Arith/IR/Arith.h"
#include "mlir/Dialect/Async/IR/Async.h"
#include "mlir/Dialect/Func/IR/FuncOps.h"
#include "mlir/Dialect/MemRef/IR/MemRef.h"
#include "mlir/Dialect/SCF/IR/SCF.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/BuiltinAttributes.h"
#include "llvm/ADT/SmallVector.h"

#include <cstdint>
#include <memory>
#include <optional>

namespace mlir::loom {

#define GEN_PASS_DEF_LOOMDOUBLEBUFFERPASS
#include "Loom/Transforms/Passes.h.inc"

namespace {

std::optional<int64_t> getConstantIndex(Value value) {
  if (auto constant = value.getDefiningOp<arith::ConstantIndexOp>())
    return constant.value();
  return std::nullopt;
}

struct PipelineCandidate {
  scf::ForOp loop;
  CopyOp copy;
  SmallVector<ComputeOp> computes;
  int64_t tripCount;
  int64_t copyCycles;
  int64_t computeCycles;
};

std::optional<PipelineCandidate> matchCandidate(scf::ForOp loop) {
  if (!loop->hasAttr("loom.double_buffer") || !loop.getInitArgs().empty())
    return std::nullopt;

  auto lowerBound = getConstantIndex(loop.getLowerBound());
  auto upperBound = getConstantIndex(loop.getUpperBound());
  auto step = getConstantIndex(loop.getStep());
  if (!lowerBound || !upperBound || !step || *lowerBound != 0 || *step != 1)
    return std::nullopt;

  int64_t tripCount = *upperBound;
  if (tripCount < 2)
    return std::nullopt;

  CopyOp copy;
  SmallVector<ComputeOp> computes;
  for (Operation &operation : loop.getBody()->without_terminator()) {
    if (auto candidateCopy = dyn_cast<CopyOp>(operation)) {
      if (copy)
        return std::nullopt;
      copy = candidateCopy;
      continue;
    }
    if (auto compute = dyn_cast<ComputeOp>(operation)) {
      computes.push_back(compute);
      continue;
    }
    return std::nullopt;
  }

  if (!copy || computes.empty() || copy.getTile() != loop.getInductionVar())
    return std::nullopt;
  if (!copy.getTarget().getDefiningOp<memref::AllocOp>())
    return std::nullopt;

  int64_t computeCycles = 0;
  for (ComputeOp compute : computes) {
    if (compute.getBuffer() != copy.getTarget() ||
        !copy->isBeforeInBlock(compute))
      return std::nullopt;
    computeCycles += compute.getCycles();
  }

  return PipelineCandidate{loop,
                           copy,
                           computes,
                           tripCount,
                           static_cast<int64_t>(copy.getCycles()),
                           computeCycles};
}

void createPipeline(const PipelineCandidate &candidate) {
  scf::ForOp loop = candidate.loop;
  CopyOp copy = candidate.copy;
  Location location = copy.getLoc();
  MLIRContext *context = loop.getContext();
  OpBuilder builder(context);

  auto bufferType = cast<MemRefType>(copy.getTarget().getType());
  builder.setInsertionPoint(loop);
  auto pongAlloc = builder.create<memref::AllocOp>(location, bufferType);

  auto always = builder.create<arith::ConstantIntOp>(location, 1, 1);
  auto prologue = builder.create<CopyAsyncOp>(
      location, async::TokenType::get(context), copy.getSource(),
      copy.getTarget(), loop.getLowerBound(), always, copy.getTileSizeAttr(),
      copy.getCyclesAttr());
  builder.create<AwaitOp>(location, prologue.getToken());

  builder.setInsertionPoint(copy);
  auto zero = builder.create<arith::ConstantIndexOp>(location, 0);
  auto two = builder.create<arith::ConstantIndexOp>(location, 2);
  auto parity =
      builder.create<arith::RemUIOp>(location, loop.getInductionVar(), two);
  auto usePing = builder.create<arith::CmpIOp>(
      location, arith::CmpIPredicate::eq, parity, zero);

  auto currentBuffer = builder.create<SelectBufferOp>(
      location, bufferType, usePing, copy.getTarget(), pongAlloc.getMemref());
  auto nextBuffer = builder.create<SelectBufferOp>(
      location, bufferType, usePing, pongAlloc.getMemref(), copy.getTarget());

  auto nextTile = builder.create<arith::AddIOp>(
      location, loop.getInductionVar(), loop.getStep());
  auto hasNext = builder.create<arith::CmpIOp>(
      location, arith::CmpIPredicate::slt, nextTile, loop.getUpperBound());
  auto nextCopy = builder.create<CopyAsyncOp>(
      location, async::TokenType::get(context), copy.getSource(),
      nextBuffer.getResult(), nextTile, hasNext, copy.getTileSizeAttr(),
      copy.getCyclesAttr());

  for (ComputeOp compute : candidate.computes)
    compute.getBufferMutable().assign(currentBuffer.getResult());

  builder.setInsertionPoint(loop.getBody()->getTerminator());
  builder.create<AwaitOp>(location, nextCopy.getToken());
  copy.erase();

  loop->removeAttr("loom.double_buffer");
  loop->setAttr("loom.pipeline", builder.getUnitAttr());
  loop->setAttr("loom.pipeline.tiles",
                builder.getI64IntegerAttr(candidate.tripCount));
  loop->setAttr("loom.pipeline.copy_cycles",
                builder.getI64IntegerAttr(candidate.copyCycles));
  loop->setAttr("loom.pipeline.compute_cycles",
                builder.getI64IntegerAttr(candidate.computeCycles));

  builder.setInsertionPointAfter(loop);
  builder.create<memref::DeallocOp>(location, pongAlloc.getMemref());
}

struct LoomDoubleBufferPass
    : impl::LoomDoubleBufferPassBase<LoomDoubleBufferPass> {
  using LoomDoubleBufferPassBase::LoomDoubleBufferPassBase;

  void runOnOperation() override {
    SmallVector<scf::ForOp> markedLoops;
    getOperation().walk([&](scf::ForOp loop) {
      if (loop->hasAttr("loom.double_buffer"))
        markedLoops.push_back(loop);
    });

    for (scf::ForOp loop : markedLoops) {
      std::optional<PipelineCandidate> candidate = matchCandidate(loop);
      if (!candidate) {
        loop.emitError()
            << "does not satisfy Loom double-buffer constraints: expected "
               "constant [0, N, 1] bounds with N >= 2, no iter_args, exactly "
               "one loom.copy from the induction variable into a memref.alloc, "
               "and one or more following loom.compute operations with no "
               "other body operations";
        signalPassFailure();
        return;
      }
      createPipeline(*candidate);
    }
  }
};

} // namespace

std::unique_ptr<Pass> createLoomDoubleBufferPass() {
  return std::make_unique<LoomDoubleBufferPass>();
}

} // namespace mlir::loom
