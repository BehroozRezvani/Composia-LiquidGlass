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

Vista needs Composia 0.4 with draggable toggles (revision `ac448eb` or later).
CMake uses an installed package or fetches the pinned revision. To use a
local checkout instead, add `-DFETCHCONTENT_SOURCE_DIR_COMPOSIA=D:/path/to/Composia`
to the configure command.

Pass `--warp` to exercise software rendering or `--opaque` to turn off transparency.

## Controls

Scroll with the mouse wheel or step between scenes with the arrows or Page Up
and Page Down. Drag the sun slider to adjust brightness. Click the moon switch
for night mode, or hold and drag it. Flick toward either end to snap there.
Escape cancels a drag.

Choose Original, Amber, Glacial or Noir from the glass menu. Escape cancels
the selection. The round arrow resets the view. Tab moves between controls.
Press M to cycle through Hybrid (the default), Frosted, Clear and Liquid.

## Rendering

The scene and the glass share a GPU texture. The pixel shader bends the
background at the rim and reflects nearby colors. Hybrid and Frosted filter
the scene before adjusting its tones. Clear preserves fine detail, and Liquid
emphasizes the bend and the directional highlights. The effect is limited to the
illustrated scene inside this window. It doesn't capture the desktop.

This is an independent experiment, unaffiliated with Apple.

[MIT License](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
