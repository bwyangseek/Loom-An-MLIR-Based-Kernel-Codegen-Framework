add_mlir_dialect_library(LoomIR
  LoomDialect.cpp
  LoomOps.cpp

  DEPENDS
  LoomDialectIncGen
  LoomOpsIncGen

  LINK_LIBS PUBLIC
  MLIRAsyncDialect
  MLIRIR
)

