#ifndef LOOM_TRANSFORMS_PASSES_H
#define LOOM_TRANSFORMS_PASSES_H

#include "mlir/Pass/Pass.h"

namespace mlir::loom {

std::unique_ptr<Pass> createLoomDoubleBufferPass();
std::unique_ptr<Pass> createLoomPipelineCostModelPass();

#define GEN_PASS_DECL
#include "Loom/Transforms/Passes.h.inc"

#define GEN_PASS_REGISTRATION
#include "Loom/Transforms/Passes.h.inc"

} // namespace mlir::loom

#endif
