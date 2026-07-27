include "mlir/IR/DialectBase.td"

def Loom_Dialect : Dialect {
  let name = "loom";
  let cppNamespace = "::mlir::loom";
  let summary = "Operations used to describe a tiled software pipeline";
  let description = [{
    Loom models the copy and compute stages that participate in a software
    pipeline.  The dialect is intentionally small so that scheduling passes can
    be inspected without depending on a particular accelerator runtime.
  }];
}

