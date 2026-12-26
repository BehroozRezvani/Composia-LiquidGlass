#include "Landscape.hpp"
#include "Glass.hpp"
#include <composia/Application.hpp>
#include <composia/Controls.hpp>
#include <composia/ElementWindow.hpp>
#include <composia/LiquidGlass.hpp>
#include <composia/Panel.hpp>
#include <composia/ScopedSurfaceDraw.hpp>
#include <composia/Text.hpp>
#include <algorithm>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.ViewManagement.h>

namespace vista {
using namespace composia;
namespace {
namespace ui = composia::controls;
using Align = layout::Align;
using Kind = ElementLayout::Kind;

// The illustration is regular application content. Only the theme reads
// the pixels behind controls. Cache the illustration until the scene changes.
class Picture {
public:
    explicit Picture(Application& app) : app_(app), painter_(app.graphics()) {}
    void paint(ScopedSurfaceDraw& draw, layout::Size size, unsigned scene, float brightness, bool night) {
        if (app_.appearance().highContrast) { return; }
        if (page_ != scene || generation_ != app_.graphics().generation()) {
            painter_.paint(image_, {1440, 960}, 1, [scene](auto& dc) { landscape(dc, scene); }, false);
            generation_ = app_.graphics().generation();
            page_ = scene;
        }
        auto* dc = draw.context().get();
        const float scale = std::max(size.width / 1440, size.height / 960);
        const float x = (size.width - 1440 * scale) / 2, y = (size.height - 960 * scale) / 2;
        dc->DrawBitmap(image_.bitmap(), {x, y, size.width - x, size.height - y});
        dc->FillRectangle({0, 0, size.width, size.height},
            draw.solid_brush(0x060e3f, 1 - brightness * (night ? .32f : 1.f)));
    }
private:
    Application& app_;
    glass::Renderer painter_;
    glass::Layer image_;
    std::uint64_t generation_{};
    unsigned page_{};
};
}

int controls_gallery(Application& app, int show, bool smoke) {
    Picture picture{app};
    auto place = std::make_shared<ui::Dropdown>(L"Landscape",
        ui::Items::strings({L"Moraine Lake", L"Lake Bled", L"Loch Lomond"}));
    place->set_selected(0);
    auto night = std::make_shared<ui::Toggle>(L"Night mode");
    auto brightness = std::make_shared<ui::Slider>(L"Brightness", 0, 100, 90);
    auto root = std::make_shared<Panel>([&](ScopedSurfaceDraw& draw, layout::Size size) {
        picture.paint(draw, size, unsigned(place->selected().value_or(0)), float(brightness->value() / 100), night->checked());
    }, ElementLayout{.kind = Kind::stack, .padding = layout::Insets::all(28),
                     .crossAlign = Align::end, .mainAlign = Align::center});
    auto card = std::make_shared<Panel>([&](ScopedSurfaceDraw& draw, layout::Size size) {
        const auto& a = app.appearance();
        const unsigned face = a.highContrast ? a.colors.window : a.dark ? 0x14141a : 0xfafaff;
        const D2D1_ROUNDED_RECT rect{{0, 0, size.width, size.height}, 28, 28};
        draw.context()->FillRoundedRectangle(rect, draw.solid_brush(face, a.highContrast ? 1.f : .76f));
    }, ElementLayout{.kind = Kind::stack, .gap = 10, .padding = layout::Insets::all(24)});
    card->set_preferred_size({326, 0});
    auto title = std::make_shared<Text>(L"Landscape");
    auto next = std::make_shared<ui::Button>(L"Next landscape", [&] {
        place->set_selected((place->selected().value_or(0) + 1) % 3);
    });
    card->add(title);
    card->add(place);
    card->add(night);
    card->add(std::make_shared<Text>(L"Brightness"));
    card->add(brightness);
    card->add(next);
    root->add(card);
    ElementWindow window{app, L"Vista  /  Liquid Glass controls", 900, 600, std::make_shared<ui::PopupHost>(root)};
    auto style = [&](const Appearance& appearance) {
        liquidglass::Theme theme{appearance};
        theme.apply(window);
        theme.apply(*title, liquidglass::TextStyle::title);
        theme.apply(*night, liquidglass::ToggleStyle::toggleSwitch);
        theme.apply(*next, liquidglass::ButtonStyle::accent);
        root->invalidate();
    };
    style(app.appearance());
    auto appearance = app.on_appearance_changed(style);
    // Transparency changes are separate from Application's color notifications.
    // Marshal them onto the UI thread and discard queued work after close.
    auto refresh = std::make_shared<std::function<void()>>([&] {
        if (window.hwnd()) { style(app.appearance()); }
    });
    const auto queue = winrt::Windows::System::DispatcherQueue::GetForCurrentThread();
    const winrt::Windows::UI::ViewManagement::UISettings settings;
    auto effects = settings.AdvancedEffectsEnabledChanged(winrt::auto_revoke,
        [queue, weak = std::weak_ptr{refresh}](const auto&, const auto&) noexcept {
            try {
                queue.TryEnqueue([weak]() noexcept {
                    try { if (auto update = weak.lock()) { (*update)(); } }
                    catch (...) { LOG_CAUGHT_EXCEPTION(); }
                });
            } catch (...) { LOG_CAUGHT_EXCEPTION(); }
        });
    auto scene = place->on_selection([&](auto) { root->invalidate(); });
    auto exposure = brightness->on_change([&](double) { root->invalidate(); });
    auto mode = night->on_change([&](bool) { root->invalidate(); });
    if (smoke) {
        window.show(SW_SHOWNOACTIVATE);
        UpdateWindow(window.hwnd());
        window.rethrow_callback_error();
        if (!window.focus_element(*next)) { return 1; }
        window.elements().key({VK_RETURN, true});
        window.elements().key({VK_RETURN, false});
        window.invalidate();
        UpdateWindow(window.hwnd());
        window.rethrow_callback_error();
        return place->selected() == 1 && night->bounds().width > 0 ? 0 : 1;
    }
    window.show(show);
    return app.run();
}
} // namespace vista
