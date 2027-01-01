# AWS — ArSaCiA Workshop

AWS is a native asset workshop for Grand Theft Auto: San Andreas.
The current format scope is RenderWare 3.6 and the PC version of the game.

## Current capabilities

- IMG archive inspection and entry extraction.
- TXD texture inspection and image import/export workflows.
- DXT texture decoding and encoding.
- DFF parsing and basic geometry inspection.
- Native desktop interface built with Dear ImGui and GLFW.

## Build requirements

- CMake 3.16 or newer
- C++17 compiler
- OpenGL development libraries
- GLFW
- Dear ImGui
- Ninja (recommended on Linux)

## Linux build

```bash
./scripts/install-deps-linux.sh
./scripts/build-linux.sh
```

The executable is produced under:

```text
build/linux/aws_workshop
```

## Windows cross-build

On Linux with MinGW installed:

```bash
./scripts/build-windows.sh
```

The 32-bit and 64-bit builds are placed under:

```text
build/win32/aws_workshop.exe
build/win64/aws_workshop.exe
```

## Development direction

The project is being developed around a few priorities:

1. Reliable binary parsing and malformed-file handling.
2. Complete IMG archive editing and rebuilding.
3. Reliable TXD import, export and mipmap preservation.
4. DFF parsing, editing, saving and rendering.
5. Additional San Andreas asset formats.
6. A unified asset browser and batch-processing workflow.

The goal is to make AWS a practical environment for inspecting,
extracting, editing, converting and managing GTA: San Andreas assets.
