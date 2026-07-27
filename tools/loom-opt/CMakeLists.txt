add_mlir_tool(loom-opt
  loom-opt.cpp
)

target_link_libraries(loom-opt PRIVATE
  LoomIR
  LoomTransforms
  MLIRArithDialect
  MLIRAsyncDialect
  MLIRFuncDialect
  MLIRMemRefDialect
  MLIRMlirOptMain
  MLIRSCFDialect
)

mlir_check_all_link_libraries(loom-opt)

