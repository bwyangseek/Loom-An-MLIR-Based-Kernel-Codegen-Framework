#!/usr/bin/env bash
set -euo pipefail

script_dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
project_dir="$(cd "${script_dir}/.." && pwd)"
build_dir="${LOOM_BUILD_DIR:-${project_dir}/build}"

if [[ ! -x "${build_dir}/bin/loom-opt" ]]; then
  "${script_dir}/build.sh"
fi

echo "=== Transformed MLIR ==="
"${build_dir}/bin/loom-opt" \
  "${project_dir}/examples/tiled-kernel.mlir" \
  --loom-double-buffer \
  --loom-pipeline-cost-model

echo
echo "=== Executable overlap benchmark ==="
"${build_dir}/benchmark/loom-double-buffer-bench"

