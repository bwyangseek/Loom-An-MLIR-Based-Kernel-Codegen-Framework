// CHECK: error: does not satisfy Loom double-buffer constraints
// CHECK-SAME: N >= 2

module {
  func.func @one_tile(%source: memref<256xf32>) {
    %c0 = arith.constant 0 : index
    %c1 = arith.constant 1 : index
    %scratch = memref.alloc() : memref<256xf32>
    "scf.for"(%c0, %c1, %c1) ({
    ^bb0(%tile: index):
      "loom.copy"(%source, %scratch, %tile) {
        cycles = 50 : i64,
        tile_size = 256 : i64
      } : (memref<256xf32>, memref<256xf32>, index) -> ()
      "loom.compute"(%scratch) {
        cycles = 75 : i64
      } : (memref<256xf32>) -> ()
      "scf.yield"() : () -> ()
    }) {loom.double_buffer} : (index, index, index) -> ()
    memref.dealloc %scratch : memref<256xf32>
    return
  }
}

