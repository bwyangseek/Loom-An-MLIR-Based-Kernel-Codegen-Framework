find_package(Threads REQUIRED)

add_executable(loom-double-buffer-bench
  double_buffer_bench.cpp
)
target_link_libraries(loom-double-buffer-bench PRIVATE Threads::Threads)

add_test(
  NAME loom-double-buffer-benchmark
  COMMAND loom-double-buffer-bench
          --tiles 8
          --elements 16384
          --copy-us 1000
          --compute-us 1000
          --rounds 2
)

