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

