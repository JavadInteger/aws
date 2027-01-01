#!/usr/bin/env bash
# Installs the native toolchain + cross compilers needed to build AWS (ArSaCiA Workshop).
set -euo pipefail

if command -v apt-get >/dev/null 2>&1; then
    sudo apt-get update
    sudo apt-get install -y \
        build-essential cmake ninja-build git pkg-config \
        libgl1-mesa-dev xorg-dev \
        libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev \
        mingw-w64
elif command -v dnf >/dev/null 2>&1; then
    sudo dnf install -y gcc gcc-c++ cmake ninja-build git mesa-libGL-devel \
        libX11-devel libXrandr-devel libXinerama-devel libXcursor-devel libXi-devel \
        mingw32-gcc mingw32-gcc-c++ mingw64-gcc mingw64-gcc-c++
elif command -v pacman >/dev/null 2>&1; then
    sudo pacman -S --needed base-devel cmake ninja git mesa \
        libx11 libxrandr libxinerama libxcursor libxi \
        mingw-w64-gcc
else
    echo "Unsupported package manager. Install: cmake, a C++17 compiler, OpenGL headers, X11 dev libs." >&2
    exit 1
fi

echo "Toolchain ready."
