---
name: setup
description: >-
  Set up this Lemmings Webolution repository for building and testing on the
  current platform (Windows MSYS2 UCRT64, Linux, macOS, or WebAssembly/Emscripten).
  Use when the user invokes /setup or asks to configure a new machine or build environment.
---

# Platform Build Setup

Follow these steps to inspect the current machine, install or locate missing
dependencies, and verify that the repo builds cleanly.

## 1. Probe the current environment

Run the cross-platform probe script from the repository root:

```sh
python .agents/skills/setup/scripts/probe_env.py --text
```

Review what is already installed vs missing across:
- **Native desktop build** (GCC 13+ or Clang with C++23 `std::format`/`std::expected`, CMake 3.28+, Ninja, SDL2 2.0.22+)
- **WebAssembly build** (Emscripten 5.0.3, Node.js, Python 3)
- **Game data** (`Lemmings Revolution/lemmings.box` and `patch.box`, never tracked in git)
- **Optional Windows agent/RE harness** (`agent/tools.windows.json`, `agent/rea-static.*.json`)

## 2. Install missing dependencies by platform

Only install what the user wants to build (ask before installing system packages).

### Windows (MSYS2 UCRT64)
- MSYS2 is located via `$env:MSYS2_ROOT` or heuristics (`C:\progs\msys2`, `C:\msys64`, `C:\msys2`, `C:\tools\msys64`) by [Invoke-Ucrt64.ps1](../../../../scripts/Invoke-Ucrt64.ps1).
- Install missing UCRT64 packages inside MSYS2 UCRT64:
  ```sh
  pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake \
    mingw-w64-ucrt-x86_64-ninja mingw-w64-ucrt-x86_64-make \
    mingw-w64-ucrt-x86_64-pkgconf mingw-w64-ucrt-x86_64-SDL2
  ```
- Do not mix multiple MSYS2 installations (`C:\msys64` vs `C:\progs\msys2`) on `PATH`.

### Linux
- **Ubuntu 24.04+ / Debian 13+**:
  ```sh
  sudo apt update && sudo apt install g++ cmake ninja-build pkg-config libsdl2-dev
  ```
- **Fedora**:
  ```sh
  sudo dnf install gcc-c++ cmake ninja-build pkgconf-pkg-config sdl2-compat-devel
  ```
- **Arch**:
  ```sh
  sudo pacman -S gcc cmake ninja pkgconf sdl2-compat
  ```

### macOS
```sh
brew install cmake ninja pkg-config sdl2
```
Use the `clang-debug` or `clang-release` CMake preset (or GCC 13+ via `brew install gcc`).

### WebAssembly (Emscripten 5.0.3, any OS)
If `emsdk` is not already installed:
```sh
git clone --depth 1 --branch 5.0.3 https://github.com/emscripten-core/emsdk.git build/emsdk
./build/emsdk/emsdk install 5.0.3
./build/emsdk/emsdk activate 5.0.3
```
Then activate `emsdk_env.sh` (bash/zsh) or `emsdk_env.ps1` (PowerShell) before configuring `emscripten-release`.

## 3. Game data check

Verify `Lemmings Revolution/lemmings.box` and `Lemmings Revolution/patch.box` exist (or ask the user where their installation / CD image is). Never add original game binaries or `.box` files to version control.

## 4. Refresh Windows agent tool registry (optional)

On a new Windows machine using the sequential agent queue (`tools/agent_control/`), preview and optionally apply detected local tool paths under `supervise.RepositoryLease`:

```sh
python .agents/skills/setup/scripts/probe_env.py --update-registry
python .agents/skills/setup/scripts/probe_env.py --update-registry --apply
```

## 5. Verify the build

- **Windows (PowerShell)**:
  ```powershell
  .\scripts\Invoke-Ucrt64.ps1 "cmake --preset dev-debug"
  .\scripts\Invoke-Ucrt64.ps1 "cmake --build --preset dev-debug --target webolution"
  ```
- **Linux**:
  ```sh
  cmake --preset gcc-release
  cmake --build --preset gcc-release --target webolution
  ```
- **macOS**:
  ```sh
  cmake --preset clang-release
  cmake --build --preset clang-release --target webolution
  ```
- **WebAssembly**:
  ```sh
  cmake --preset emscripten-release
  cmake --build --preset emscripten-release
  python scripts/serve-web.py
  ```
