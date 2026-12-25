# Vista

A Liquid Glass prototype for [Composia](https://github.com/BehroozRezvani/Composia)
on Windows. Scroll the scenery under the floating controls to see the lensing.
The artwork is drawn locally with Direct2D.

## Build

Use [Composia's Windows toolchain](https://github.com/BehroozRezvani/Composia#requirements)
with the Windows SDK shader compiler (`fxc`). From an x64 Visual Studio developer
PowerShell with `VCPKG_ROOT` set to a vcpkg checkout, run

```powershell
cmake -S . -B out/build -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build out/build
ctest --test-dir out/build --output-on-failure
./out/build/vista.exe
```

The build uses Composia 0.4 or fetches a tested revision. Pass `--warp` to
exercise software rendering or `--opaque` to turn off transparency.

## Controls

Scroll with the mouse wheel or step between scenes with the arrows or Page Up
and Page Down. Drag the sun slider to adjust brightness or use the moon
switch for night mode. Choose Original, Amber, Glacial or Noir from the glass
menu. Escape cancels the selection. The round arrow resets the view. Tab
moves between controls.

## Rendering

The scene and the glass share a GPU texture. The pixel shader bends the
background using a curved bevel, samples nearby colors for reflections and
moves the highlights with the pointer. The effect is limited to the
illustrated scene inside this window. It doesn't capture the desktop.

This is an independent experiment, unaffiliated with Apple.

[MIT License](LICENSE)
