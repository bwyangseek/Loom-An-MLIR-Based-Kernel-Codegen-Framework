find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_program(LOOM_FILECHECK
  NAMES FileCheck
  HINTS ${LLVM_TOOLS_BINARY_DIR}
  REQUIRED
)

function(add_loom_filecheck_test name input)
  add_test(
    NAME ${name}
    COMMAND
      ${Python3_EXECUTABLE}
      ${CMAKE_CURRENT_SOURCE_DIR}/run_filecheck.py
      $<TARGET_FILE:loom-opt>
      ${LOOM_FILECHECK}
      ${CMAKE_CURRENT_SOURCE_DIR}/${input}
      ${ARGN}
  )
endfunction()

add_loom_filecheck_test(
  loom-double-buffer-ir
  double-buffer.mlir
  --loom-double-buffer
  --loom-pipeline-cost-model
)

add_loom_filecheck_test(
  loom-double-buffer-no-marker
  no-marker.mlir
  --loom-double-buffer
)

add_loom_filecheck_test(
  loom-double-buffer-rejects-invalid-loop
  invalid-loop.mlir
  --expect-failure
  --loom-double-buffer
)

add_custom_target(check-loom
  COMMAND
    ${CMAKE_CTEST_COMMAND}
    --test-dir ${PROJECT_BINARY_DIR}
    --output-on-failure
  DEPENDS loom-opt loom-double-buffer-bench
  USES_TERMINAL
)
