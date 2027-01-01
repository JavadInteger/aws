# Building AWS on Windows

AWS (ArSaCiA Workshop) supports a Windows x64 build configuration.

## Supported build environment

Recommended:

- Windows 10 or Windows 11, x64
- Visual Studio 2022
- Desktop development with C++
- CMake 3.21 or newer
- Git
- Internet access for the initial dependency download

The project uses:

- C++17
- GLFW
- Dear ImGui
- OpenGL
- stb image libraries

## Configure

Open a Developer PowerShell for Visual Studio 2022 in the AWS
project directory.

```powershell
cmake -S . -B build-windows -A x64 `
  -DAWS_FETCH_DEPS=ON `
  -DAWS_CONSOLE=ON
```

## Build

```powershell
cmake --build build-windows --config Release --parallel
```

## Run tests

```powershell
ctest --test-dir build-windows `
  -C Release `
  --output-on-failure
```

## Run AWS

```powershell
.\build-windows\Release\aws_workshop.exe
```

## MinGW alternative

A MinGW-w64 toolchain can also be used with CMake.

```powershell
cmake -S . -B build-mingw `
  -G "MinGW Makefiles" `
  -DAWS_FETCH_DEPS=ON `
  -DAWS_STATIC_RUNTIME=ON

cmake --build build-mingw --parallel
```

## Notes

- The default Windows target is x64.
- `AWS_USE_LIBRW` remains disabled by default.
- The initial configure may download GLFW, Dear ImGui and stb files.
- DFF editing and saving are not implied by Windows compatibility.
- A successful Windows CI build does not replace real application testing.

Windows compatibility should be considered verified only after the
Windows CI build and runtime tests have passed.

## Continuous Integration

The repository contains GitHub Actions workflows for:

- Linux x64 builds using GCC, CMake and Ninja.
- Windows x64 builds using MSVC and Visual Studio.
- CTest execution on both platforms.
- Build artifact uploads for inspection.

The Windows workflow uses MSVC. The local
`scripts/build-windows.sh` script provides a separate MinGW
cross-compilation path from Linux.

A successful CI build verifies compilation and the registered
automated tests. It does not by itself establish runtime compatibility
on every Windows version or hardware configuration.

Windows compatibility should be considered verified only after
the Windows CI build, tests and practical runtime checks have passed.
