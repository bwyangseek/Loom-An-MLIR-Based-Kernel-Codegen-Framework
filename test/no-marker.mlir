// CHECK-LABEL: func.func @unmarked
// CHECK: "loom.copy"
// CHECK: "loom.compute"
// CHECK-NOT: "loom.copy_async"
// CHECK-NOT: loom.pipeline

module {
  func.func @unmarked(%source: memref<1024xf32>) {
    %c0 = arith.constant 0 : index
    %c1 = arith.constant 1 : index
    %c4 = arith.constant 4 : index
    %scratch = memref.alloc() : memref<256xf32>
    "scf.for"(%c0, %c4, %c1) ({
    ^bb0(%tile: index):
      "loom.copy"(%source, %scratch, %tile) {
        cycles = 50 : i64,
        tile_size = 256 : i64
      } : (memref<1024xf32>, memref<256xf32>, index) -> ()
      "loom.compute"(%scratch) {
        cycles = 75 : i64
      } : (memref<256xf32>) -> ()
      "scf.yield"() : () -> ()
    }) : (index, index, index) -> ()
    memref.dealloc %scratch : memref<256xf32>
    return
  }
}

