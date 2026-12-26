#include "Backdrop.hpp"
#include <winrt/Windows.UI.ViewManagement.h>

namespace composia::liquidglass {
namespace {
bool effects_enabled() {
    try { return winrt::Windows::UI::ViewManagement::UISettings{}.AdvancedEffectsEnabled(); }
    catch (...) { return false; }
}
}

Theme::Theme(const Appearance& a, Material material)
    : tokens_(controls::StyleTokens::from(a)), dark_(a.dark), contrast_(a.highContrast),
      animations_(a.animations && !a.highContrast) {
    if (contrast_) {
        const auto& c = a.colors;
        colors_ = {c.window, c.windowText, c.windowText, c.windowText, c.windowText,
                   c.highlight, c.highlightText, c.window};
        return;
    }
    colors_ = dark_ ? Palette{0x1c1c1e, 0xf5f5f7, 0xc7c7cc, 0x55555a, 0x48484a, 0x164e88, 0xffffff, 0x303034}
                    : Palette{0xf2f2f7, 0x1c1c1e, 0x525257, 0xc7c7cc, 0xd1d1d6, 0xcde5ff, 0x07366b, 0xfafafd};
    tokens_.foreground = colors_.text;
    tokens_.background = dark_ ? 0x2c2c2e : 0xffffff;
    tokens_.border = colors_.separator;
    tokens_.radius = 10;
    tokens_.padding = 12;
    if (material != Material::opaque && effects_enabled()) {
        backdrop_ = std::make_shared<detail::Backdrop>(material, dark_);
    }
}
} // namespace composia::liquidglass
