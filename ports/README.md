# Install with vcpkg

The overlay provides `composia-liquidglass` and the Composia 0.4 revision it needs.
It builds Debug and Release libraries for Windows x64.

Put this overlay before other Composia overlays, including WinUI 3 and Material 3.
Earlier 0.4 snapshots lack the repaint and drag APIs. Use revision `259a9cd`
or later for the app and theme. If you already build
Composia with FetchContent or `add_subdirectory`, use the
[source instructions](../README.md#installation) instead.

From your app's directory, get the overlay and add the theme to your
`vcpkg.json` dependencies.

```powershell
git clone --depth 1 --branch v0.1.0 https://github.com/BehroozRezvani/Composia-LiquidGlass.git vendor/Composia-LiquidGlass
```

```json
{ "dependencies": ["composia-liquidglass"] }
```

In `CMakeLists.txt`, use the static runtime before creating the app target.

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

find_package(ComposiaLiquidGlass 0.1 CONFIG REQUIRED)
add_executable(my_app WIN32 main.cpp ${COMPOSIA_MANIFEST})
target_link_libraries(my_app PRIVATE Composia::LiquidGlass)
```

Use an x64 Visual Studio developer PowerShell with `VCPKG_ROOT` set to your
vcpkg checkout.

```powershell
cmake -S . -B build -G "Ninja Multi-Config" -DCMAKE_CXX_COMPILER=clang-cl `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  "-DVCPKG_OVERLAY_PORTS=$PWD/vendor/Composia-LiquidGlass/ports" -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build --config Release
```
