# Composia Liquid Glass

A Liquid Glass theme for [Composia](https://github.com/BehroozRezvani/Composia)
on Windows. Buttons, menus and moving thumbs refract the content painted
behind them using Direct2D and Direct3D 11.

## Installation

In an existing Composia app, add this after `add_executable`. Replace
`my_app` with your target name.

```cmake
include(FetchContent)

FetchContent_Declare(ComposiaLiquidGlass
    GIT_REPOSITORY https://github.com/BehroozRezvani/Composia-LiquidGlass.git
    GIT_TAG v0.1.4)
FetchContent_MakeAvailable(ComposiaLiquidGlass)

target_link_libraries(my_app PRIVATE Composia::LiquidGlass)
```

The theme requires Composia 0.4. CMake reuses your `Composia::Controls` target
or installed SDK and fetches a tested revision if neither is available.
If you use a prebuilt theme, rebuild it when you change the Composia SDK.
The Windows SDK shader compiler (`fxc`) is required.

<details>
<summary>Starting a new app</summary>

Use [Composia's Windows toolchain](https://github.com/BehroozRezvani/Composia#requirements).
Save the [usage example](#usage) as `main.cpp` and put these files beside it.

`vcpkg.json`

```json
{ "dependencies": ["wil", "cppwinrt"] }
```

`CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.25)
project(my_app LANGUAGES CXX)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
FetchContent_Declare(ComposiaLiquidGlass
    GIT_REPOSITORY https://github.com/BehroozRezvani/Composia-LiquidGlass.git
    GIT_TAG v0.1.4)
FetchContent_MakeAvailable(ComposiaLiquidGlass)

add_executable(my_app WIN32 main.cpp ${COMPOSIA_MANIFEST})
target_link_libraries(my_app PRIVATE Composia::LiquidGlass)
```

From an x64 Visual Studio developer PowerShell with `VCPKG_ROOT` set to your
vcpkg checkout, run

```powershell
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static
cmake --build build
./build/my_app.exe
```

</details>

[Install with vcpkg](ports/README.md)

## Usage

Apply the theme to the window first, then set individual control styles.
Keep the connection alive to follow Windows appearance changes.

```cpp
#include <composia/Application.hpp>
#include <composia/ElementWindow.hpp>
#include <composia/LiquidGlass.hpp>
#include <memory>

namespace look = composia::liquidglass;

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int show) {
    using namespace composia;
    Application app;
    auto sync = std::make_shared<controls::Toggle>(L"Automatic sync");
    auto panel = std::make_shared<Element>(ElementLayout{
        .kind = ElementLayout::Kind::stack, .padding = layout::Insets::all(20)});
    panel->add(sync);
    ElementWindow window(app, L"Settings", 320, 160, panel);

    auto style = [&](const Appearance& appearance) {
        look::Theme theme{appearance};
        theme.apply(window);
        theme.apply(*sync, look::ToggleStyle::toggleSwitch);
    };
    style(app.appearance());
    auto follow = app.on_appearance_changed(style);
    window.show(show);
    return app.run();
}
```

Use `theme.apply_tree(*panel)` for a subtree. Style controls added later,
context menus and suggestion controllers directly with `theme.apply`.

If you add controls or custom list rows at runtime, keep `theme` outside
the lambda and replace it on each appearance change. Use that same instance
for the window and new controls so glass tracks the areas behind them.

The default material is `hybrid`. Pass `look::Material::frosted`, `clear`,
`liquid` or `opaque` as the second argument to `Theme` to change it.
High contrast and disabled transparency use opaque controls. The
[gallery](gallery/Controls.cpp) also follows transparency changes, which
Windows reports separately.

Glass samples content painted earlier on the same opaque window surface.
Use `composia::controls::PopupHost` for glass menus inside the window.
Separate popup windows use solid colors. Native child windows, hosted
compositor visuals and the desktop are outside the sampled surface.

Progress rings request at least 32 DIPs. To use a smaller ring, call
`set_label_measure({})` on the control after applying the theme.
Set custom text box sizes after applying the theme.

Context menus measure labels and shortcuts when opened. With an SDK
that predates `ContextMenu::set_measure`, size menus in the app.

For focus cues above opaque content, use a Composia SDK with
`ScrollView::set_overlay_renderer` and a second renderer in
`List::set_row_renderer`. With older SDKs, leave the edges of rows clear
and do the same for the viewport when no scrollbar is visible.

## Gallery

To build Vista from the theme checkout, run these commands in an x64 Visual Studio
developer PowerShell with `VCPKG_ROOT` set.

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

Run the optional `GLASS_DESKTOP_TESTS` on an isolated desktop to check
partial paints and popup behavior.

This independent project is unaffiliated with Apple.

[MIT License](LICENSE) · [Third-party notices](THIRD_PARTY_NOTICES.md)
