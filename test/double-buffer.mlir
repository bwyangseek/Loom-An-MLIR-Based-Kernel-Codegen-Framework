// CHECK-LABEL: func.func @tiled_kernel
// CHECK-DAG: loom.cost.baseline_cycles = 3200 : i64
// CHECK-DAG: loom.cost.pipelined_cycles = 2000 : i64
// CHECK-DAG: loom.cost.estimated_speedup = 1.600000e+00 : f64
// CHECK: %[[PING:.*]] = memref.alloc() : memref<256xf32>
// CHECK: %[[PONG:.*]] = memref.alloc() : memref<256xf32>
// CHECK: %[[PROLOGUE:.*]] = "loom.copy_async"
// CHECK: "loom.await"(%[[PROLOGUE]])
// CHECK: scf.for %[[IV:.*]] =
// CHECK: %[[CURRENT:.*]] = "loom.select_buffer"
// CHECK: %[[NEXT:.*]] = "loom.select_buffer"
// CHECK: %[[NEXT_COPY:.*]] = "loom.copy_async"
// CHECK: "loom.compute"(%[[CURRENT]])
// CHECK: "loom.await"(%[[NEXT_COPY]])
// CHECK: } {loom.cost.baseline_cycles = 3200 : i64
// CHECK-SAME: loom.cost.pipelined_cycles = 2000 : i64
// CHECK-SAME: loom.pipeline
// CHECK: memref.dealloc %[[PONG]]
// CHECK: memref.dealloc %[[PING]]
// CHECK-NOT: "loom.copy"(

module {
  func.func @tiled_kernel(%source: memref<4096xf32>) {
    %c0 = arith.constant 0 : index
    %c1 = arith.constant 1 : index
    %c16 = arith.constant 16 : index
    %scratch = memref.alloc() : memref<256xf32>
    "scf.for"(%c0, %c16, %c1) ({
    ^bb0(%tile: index):
      "loom.copy"(%source, %scratch, %tile) {
        cycles = 80 : i64,
        tile_size = 256 : i64
      } : (memref<4096xf32>, memref<256xf32>, index) -> ()
      "loom.compute"(%scratch) {
        cycles = 120 : i64
      } : (memref<256xf32>) -> ()
      "scf.yield"() : () -> ()
    }) {loom.double_buffer} : (index, index, index) -> ()
    memref.dealloc %scratch : memref<256xf32>
    return
  }
}
