#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project_dir="$(cd "${script_dir}/.." && pwd)"
llvm_prefix="${LOOM_LLVM_PREFIX:-/opt/homebrew/opt/llvm@19}"
build_dir="${LOOM_BUILD_DIR:-${project_dir}/build}"

cmake -S "${project_dir}" -B "${build_dir}" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DMLIR_DIR="${llvm_prefix}/lib/cmake/mlir" \
  -DLLVM_DIR="${llvm_prefix}/lib/cmake/llvm"
cmake --build "${build_dir}" --target loom-opt loom-double-buffer-bench

