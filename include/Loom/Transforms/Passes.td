include "mlir/Pass/PassBase.td"

def LoomDoubleBufferPass
    : Pass<"loom-double-buffer", "mlir::func::FuncOp"> {
  let summary = "Pipeline a tiled copy and compute loop with two buffers";
  let description = [{
    Rewrites a marked scf.for loop containing loom.copy and loom.compute into
    a prologue plus a steady-state ping-pong schedule.
  }];
  let constructor = "mlir::loom::createLoomDoubleBufferPass()";
  let dependentDialects = [
    "mlir::arith::ArithDialect",
    "mlir::async::AsyncDialect",
    "mlir::memref::MemRefDialect",
    "mlir::scf::SCFDialect",
    "mlir::loom::LoomDialect"
  ];
}

def LoomPipelineCostModelPass
    : Pass<"loom-pipeline-cost-model", "mlir::func::FuncOp"> {
  let summary = "Attach an analytical cycle estimate to pipelined functions";
  let description = [{
    Compares a sequential copy/compute schedule with the generated two-stage
    software pipeline and records the estimates as function attributes.
  }];
  let constructor = "mlir::loom::createLoomPipelineCostModelPass()";
}

