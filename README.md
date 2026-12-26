# Composia Liquid Glass

A Liquid Glass theme for [Composia](https://github.com/BehroozRezvani/Composia)
on Windows. Buttons, menus and moving thumbs refract the content painted
behind them using Direct2D and Direct3D 11.

## Installation

After setting up Composia and creating your application target, add

```cmake
include(FetchContent)
FetchContent_Declare(ComposiaLiquidGlass
    GIT_REPOSITORY https://github.com/BehroozRezvani/Composia-LiquidGlass.git
    GIT_TAG 3e385a3c55167b608a88ced4b84e3b2f46d7c674)
FetchContent_MakeAvailable(ComposiaLiquidGlass)
target_link_libraries(my_app PRIVATE Composia::LiquidGlass)
```

The build uses your `Composia::Controls` target, an installed Composia 0.4 SDK,
or the pinned source revision. Use revision `259a9cd` or later and the
[Composia toolchain](https://github.com/BehroozRezvani/Composia#requirements)
with the Windows SDK shader compiler (`fxc`).

[Install with vcpkg](ports/README.md)

## Usage

Apply the theme before showing the window. Keep the same theme for controls
you add later, including custom list rows.

```cpp
#include <composia/LiquidGlass.hpp>

namespace glass = composia::liquidglass;

glass::Theme theme{app.appearance()};
theme.apply(window);
theme.apply(*save, glass::ButtonStyle::accent);
theme.apply(*night, glass::ToggleStyle::toggleSwitch);
```

The default material is `hybrid`. Pass `glass::Material::frosted`, `clear`,
`liquid` or `opaque` as the second constructor argument to change it.
Recreate and reapply the theme for appearance changes. High contrast and
disabled transparency use opaque controls.

Glass samples earlier drawing on the same opaque window surface. Use
`composia::controls::PopupHost` for glass menus inside the window. Separate
popup windows use solid colors. Native child windows, hosted compositor
visuals and the desktop are outside the sampled surface. The theme sets
the window's damage expander so nearby changes update reflections.

## Vista

From an x64 Visual Studio developer PowerShell with `VCPKG_ROOT` set, run

```powershell
cmake -S . -B out/build -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build out/build
ctest --test-dir out/build --output-on-failure
./out/build/vista.exe --controls
```

To use a local Composia checkout, pass
`-DFETCHCONTENT_SOURCE_DIR_COMPOSIA=D:/path/to/Composia` when configuring.

The [controls view](gallery/Controls.cpp) uses the public theme. Run Vista
without arguments for the landscape demo. Scroll to change scenes, drag the
sun slider or flick the moon switch. Escape cancels a drag. Press M to cycle
materials. Use `--warp` for software rendering or `--opaque` for solid controls.

This independent project is unaffiliated with Apple.

[MIT License](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
