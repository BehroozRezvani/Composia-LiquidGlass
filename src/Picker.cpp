#include "Backdrop.hpp"
#include "Drawing.hpp"
#include "Motion.hpp"
#include "Rows.hpp"
#include <composia/Picker.hpp>
#include <dwmapi.h>
#include <cmath>
#include <algorithm>

namespace composia::liquidglass {
namespace {
using namespace detail;

StyleTokens menu_tokens(const Theme& theme) {
    auto t = theme.tokens();
    t.background = theme.colors().menu;
    t.foreground = theme.colors().text;
    t.border = theme.colors().separator;
    return t;
}

void arrow(const Paint& p, float x, float y, float turn, Brush ink) {
    const float d = 2.25f * (1 - 2 * turn);
    auto* dc = p.draw.context().get();
    dc->DrawLine({x - 5, y - d}, {x, y + d}, ink, 1.6f);
    dc->DrawLine({x, y + d}, {x + 5, y - d}, ink, 1.6f);
}
}

void Theme::apply(controls::Picker& picker) const {
    picker.set_tokens(tokens_);
    const bool menu = picker.popup().role() == controls::ListRole::menu;
    auto value = menu ? Label::attach(picker, tokens_.fontSize, 56, 44)
                      : std::make_shared<Label>(DWRITE_FONT_WEIGHT_MEDIUM);
    if (!menu) {
        // The name is visible only while the selection is empty. Keep the
        // subscription for exactly as long as this measurement is installed.
        auto changed = std::make_shared<Connection>(picker.on_selection([&picker](auto) {
            picker.invalidate_measure();
        }));
        picker.set_label_measure([&picker, changed, value, font = tokens_.fontSize](std::wstring_view text) {
            const float placeholder = picker.selected() ? 0.f : value->measure(text, font).width + 56;
            return layout::Size{std::max(112 * font / 14, placeholder),
                                std::max(44.f, std::ceil(font * 20 / 14) + 16)};
        });
    }
    auto lens = backdrop_ ? backdrop_->attach(picker) : nullptr;
    picker.set_renderer([lens, &picker, menu, glass = backdrop_, colors = colors_, contrast = contrast_, value,
                         motion = Motion{animations_}, angle = Transition{}]
        (ScopedSurfaceDraw& draw, const controls::Control& c, State s, const StyleTokens& t) mutable {
        const auto r = bounds(c);
        const bool expanded = picker.expanded();
        const Paint p{draw, t, s, colors, contrast};
        const bool hot = contrast && !s.disabled && (s.hovered || s.pressed || expanded);
        const Rect face{4, 4, r.width - 8, r.height - 8};
        const float radius = std::max(0.f, face.height / 2);
        if (!lens || s.disabled || !glass->draw(lens->tile, draw, {r, radius, 4})) {
            p.fill(face, radius, p.brush(hot ? t.accent : t.background));
            p.outline(face, radius, contrast ? p.text(hot) : p.brush(t.border));
        }
        p.layer(face, radius, t.foreground);
        const auto text = !menu && picker.selected()
            ? picker.selected_text() : c.name();
        value->paint(draw, text, t.fontSize, {18, 0, r.width - 54, r.height}, p.text(hot));
        auto frame = motion.frame();
        const float turn = angle.to(frame, expanded ? 1.f : 0.f);
        arrow(p, r.width - 22, r.height / 2, turn, p.text(hot));
        if (frame.moving) { motion.request([&picker] { picker.invalidate(); }); }
        p.focus(r, r.height / 2);
    });

    const auto t = menu_tokens(*this);
    picker.set_popup_tokens(t);
    picker.set_popup_renderer({});
    set_rows(picker, rows(picker.popup(), *this));
    picker.set_popup_presentation({
        .minimumRowHeight = 36 * tokens_.fontSize / 14,
        .padding = 6,
        .paintHost = [t, glass = backdrop_, colors = colors_, contrast = contrast_, tile = std::make_shared<Backdrop::Tile>()]
            (ScopedSurfaceDraw& draw, layout::Size size) {
            const Paint p{draw, t, {}, colors, contrast};
            Rect r{0, 0, size.width, size.height};
            if (!glass || !glass->draw(*tile, draw, {r, 14, 2})) {
                p.fill(r, 14, p.brush(t.background));
                p.outline(r, 14, p.brush(t.border));
            }
        },
        .prepareWindow = [t, animate = animations_](PopupWindow& window) {
            window.set_background(t.background);
            (void)window.set_backdrop(Window::Backdrop::none);
            const auto corners = DWMWCP_ROUND;
            (void)DwmSetWindowAttribute(window.hwnd(), DWMWA_WINDOW_CORNER_PREFERENCE, &corners, sizeof(corners));
            const COLORREF border = RGB(t.border >> 16, t.border >> 8, t.border);
            (void)DwmSetWindowAttribute(window.hwnd(), DWMWA_BORDER_COLOR, &border, sizeof(border));
            auto& target = window.composition_target();
            const auto& canvas = target.canvas();
            canvas.StopAnimation(L"Opacity");
            canvas.Opacity(1);
            // The window can reopen with different colors and motion preferences.
            const auto red = static_cast<std::uint8_t>(t.background >> 16);
            const auto green = static_cast<std::uint8_t>(t.background >> 8);
            const auto blue = static_cast<std::uint8_t>(t.background);
            window.set_dark(.2126 * red + .7152 * green + .0722 * blue <= 127.5);
            if (animate || target.root().Parent()) { target.set_background({255, red, green, blue}); }
            if (animate) {
                auto fade = canvas.Compositor().CreateScalarKeyFrameAnimation();
                fade.InsertKeyFrame(0, 0);
                fade.InsertKeyFrame(1, 1);
                fade.Duration(std::chrono::milliseconds{fast});
                canvas.StartAnimation(L"Opacity", fade);
            }
        }
    });
}

void Theme::apply(controls::ContextMenu& menu) const {
    const auto palette = menu_tokens(*this);
    menu.set_tokens(palette);
    []([[maybe_unused]] auto& target, [[maybe_unused]] float fontSize) {
        if constexpr (requires { target.set_measure({}); }) {
            target.set_measure([fontSize](const controls::List& list) { return measure_menu(list, fontSize); });
        }
    }(menu, palette.fontSize);
    set_rows(menu, rows(menu.list(), *this));
}

void Theme::apply(controls::AutoSuggest& suggestions) const {
    suggestions.set_tokens(menu_tokens(*this));
    set_rows(suggestions, rows(suggestions.popup(), *this));
}

} // namespace composia::liquidglass
