#!/usr/bin/env bash
# Cross-compiles the Windows builds from Linux using mingw-w64.
# Output: build/win32/aws_workshop.exe and build/win64/aws_workshop.exe
set -euo pipefail
cd "$(dirname "$0")/.."

echo "==> 32-bit (runs on Win7/10/11 x86 and x64)"
cmake -S . -B build/win32 \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw32.cmake \
      -DCMAKE_BUILD_TYPE=Release \
      -DAWS_FETCH_DEPS=ON
cmake --build build/win32 -j "$(nproc)"

echo "==> 64-bit (runs on Win7 x64 and newer)"
cmake -S . -B build/win64 \
      -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
      -DCMAKE_BUILD_TYPE=Release \
      -DAWS_FETCH_DEPS=ON
cmake --build build/win64 -j "$(nproc)"

echo "Done: build/win32/aws_workshop.exe  build/win64/aws_workshop.exe"
