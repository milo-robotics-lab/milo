#!/usr/bin/env bash
set -euo pipefail

echo '=== Architecture ==='
uname -m

echo '=== CUDA ==='
nvcc --version | tail -n 4

echo '=== TensorRT ==='
if command -v python3 >/dev/null 2>&1; then
  python3 -c 'import tensorrt as trt; print("TensorRT Python:", trt.__version__)'
fi

TRT_HEADER=$(find /usr/include /usr/local -name NvInfer.h -print -quit 2>/dev/null || true)
TRT_LIB=$(ldconfig -p | grep -m1 'libnvinfer.so' || true)
[ -n "$TRT_HEADER" ] || { echo 'FAIL: NvInfer.h missing'; exit 1; }
[ -n "$TRT_LIB" ] || { echo 'FAIL: libnvinfer.so missing'; exit 1; }
echo "Header: $TRT_HEADER"
echo "Library: $TRT_LIB"

echo '=== Core Systems ==='
cmake -S . -B build/jetson -DBUILD_ROS2=OFF
cmake --build build/jetson -j2
ctest --test-dir build/jetson --output-on-failure
