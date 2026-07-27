add_mlir_dialect_library(LoomTransforms
  DoubleBuffer.cpp
  PipelineCostModel.cpp

  DEPENDS
  LoomPassesIncGen

  LINK_LIBS PUBLIC
  LoomIR
  MLIRArithDialect
  MLIRAsyncDialect
  MLIRFuncDialect
  MLIRIR
  MLIRMemRefDialect
  MLIRPass
  MLIRSCFDialect
)

