include "Loom/Dialect/Loom/IR/LoomDialect.td"
include "mlir/IR/OpBase.td"

class Loom_Op<string mnemonic, list<Trait> traits = []>
    : Op<Loom_Dialect, mnemonic, traits>;

def Loom_CopyOp : Loom_Op<"copy"> {
  let summary = "Synchronous copy of one source tile into scratch memory";
  let arguments = (ins AnyMemRef:$source, AnyMemRef:$target, Index:$tile,
                       I64Attr:$tile_size, I64Attr:$cycles);
  let hasVerifier = 1;
}

def Loom_CopyAsyncOp : Loom_Op<"copy_async"> {
  let summary = "Predicated asynchronous copy of one source tile";
  let arguments = (ins AnyMemRef:$source, AnyMemRef:$target, Index:$tile,
                       I1:$predicate, I64Attr:$tile_size, I64Attr:$cycles);
  let results = (outs AnyType:$token);
  let hasVerifier = 1;
}

def Loom_AwaitOp : Loom_Op<"await"> {
  let summary = "Wait for a Loom asynchronous copy token";
  let arguments = (ins AnyType:$token);
  let hasVerifier = 1;
}

def Loom_SelectBufferOp : Loom_Op<"select_buffer"> {
  let summary = "Choose one of two scratch buffers";
  let arguments = (ins I1:$condition, AnyMemRef:$true_buffer,
                       AnyMemRef:$false_buffer);
  let results = (outs AnyMemRef:$result);
  let hasVerifier = 1;
}

def Loom_ComputeOp : Loom_Op<"compute"> {
  let summary = "Abstract compute stage consuming one scratch tile";
  let arguments = (ins AnyMemRef:$buffer, I64Attr:$cycles);
  let hasVerifier = 1;
}
