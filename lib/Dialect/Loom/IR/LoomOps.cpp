#include "Loom/Dialect/Loom/IR/LoomOps.h"

#include "mlir/Dialect/Async/IR/AsyncTypes.h"
#include "mlir/IR/Builders.h"
#include "mlir/IR/Diagnostics.h"

using namespace mlir;
using namespace mlir::loom;

namespace {

LogicalResult verifyCopyShape(Operation *op, Value source, Value target,
                              IntegerAttr tileSize, IntegerAttr cycles) {
  auto sourceType = cast<MemRefType>(source.getType());
  auto targetType = cast<MemRefType>(target.getType());

  if (sourceType.getElementType() != targetType.getElementType())
    return op->emitOpError("requires source and target element types to match");
  if (targetType.getRank() != 1 || !targetType.hasStaticShape())
    return op->emitOpError("requires a statically shaped rank-1 target");
  if (tileSize.getInt() <= 0)
    return op->emitOpError("requires a positive tile_size");
  if (targetType.getNumElements() != tileSize.getInt())
    return op->emitOpError("requires tile_size to equal target element count");
  if (cycles.getInt() <= 0)
    return op->emitOpError("requires a positive cycle estimate");
  return success();
}

} // namespace

LogicalResult CopyOp::verify() {
  return verifyCopyShape(*this, getSource(), getTarget(), getTileSizeAttr(),
                         getCyclesAttr());
}

LogicalResult CopyAsyncOp::verify() {
  if (!isa<async::TokenType>(getToken().getType()))
    return emitOpError("must return an !async.token");
  return verifyCopyShape(*this, getSource(), getTarget(), getTileSizeAttr(),
                         getCyclesAttr());
}

LogicalResult AwaitOp::verify() {
  if (!isa<async::TokenType>(getToken().getType()))
    return emitOpError("requires an !async.token");
  return success();
}

LogicalResult SelectBufferOp::verify() {
  if (getTrueBuffer().getType() != getFalseBuffer().getType() ||
      getTrueBuffer().getType() != getResult().getType())
    return emitOpError("requires both inputs and the result to have one type");
  return success();
}

LogicalResult ComputeOp::verify() {
  if (getCycles() <= 0)
    return emitOpError("requires a positive cycle estimate");
  return success();
}

#define GET_OP_CLASSES
#include "Loom/Dialect/Loom/IR/LoomOps.cpp.inc"
