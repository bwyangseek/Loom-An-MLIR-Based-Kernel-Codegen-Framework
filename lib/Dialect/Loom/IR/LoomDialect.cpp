#include "Loom/Dialect/Loom/IR/LoomDialect.h"
#include "Loom/Dialect/Loom/IR/LoomOps.h"

#include "mlir/IR/DialectImplementation.h"

#include "Loom/Dialect/Loom/IR/LoomDialect.cpp.inc"

using namespace mlir;
using namespace mlir::loom;

void LoomDialect::initialize() {
  addOperations<
#define GET_OP_LIST
#include "Loom/Dialect/Loom/IR/LoomOps.cpp.inc"
      >();
}
