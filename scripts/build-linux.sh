#!/usr/bin/env bash
# Native Linux build (GCC or Clang).
#   ./scripts/build-linux.sh              -> Release with default compiler
#   CC=clang CXX=clang++ ./scripts/build-linux.sh
set -euo pipefail
cd "$(dirname "$0")/.."

BUILD_DIR="${BUILD_DIR:-build/linux}"

cmake -S . -B "$BUILD_DIR" \
      -G Ninja \
      -DCMAKE_BUILD_TYPE=Release \
      -DAWS_FETCH_DEPS=ON

cmake --build "$BUILD_DIR" -j "$(nproc)"
echo "Binary: $BUILD_DIR/aws_workshop"
