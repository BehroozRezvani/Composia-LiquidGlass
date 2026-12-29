#include "Backdrop.hpp"
#include "Drawing.hpp"
#include "Motion.hpp"
#include "Physics.hpp"
#include <algorithm>
#include <cmath>

namespace composia::liquidglass {
void Theme::apply(controls::Button& button, ButtonStyle style) const {
    using namespace detail;
    button.set_tokens(tokens_);
    auto label = Label::attach(button, tokens_.fontSize, 36, 44, DWRITE_TEXT_ALIGNMENT_CENTER);
    auto surface = backdrop_ && style != ButtonStyle::plain ? backdrop_->attach(button) : nullptr;
    button.set_renderer([surface, &button, style, label, colors = colors_, contrast = contrast_, glass = backdrop_,
                         motion = Motion{animations_}, hover = Transition{}, pressure = Spring{}]
        (ScopedSurfaceDraw& draw, const controls::Control& c, State s, const StyleTokens& t) mutable {
        const Paint p{draw, t, s, colors, contrast};
        const auto r = bounds(c);
        auto frame = motion.frame();
        if (s.disabled) { frame.enabled = false; }
        const float hot = hover.to(frame, s.hovered && !s.disabled ? 1.f : 0.f);
        bool pressing = pressure.to(s.pressed && !s.disabled ? 1.f : 0.f, frame.now, frame.enabled);
        if (std::abs(pressure.value - pressure.target) < .01f && std::abs(pressure.velocity) < .15f) {
            pressure.value = pressure.target;
            pressure.velocity = 0;
            pressing = false;
        }
        if (frame.moving || pressing) {
            motion.request([&button] { button.invalidate(); });
        }
        const bool accent = !s.disabled && (style == ButtonStyle::accent ||
            (contrast && (s.pressed || s.hovered)));
        const float inset = std::clamp(5.f - 1.6f * hot - 1.7f * pressure.value,
                                      1.f, 5.f);
        const Rect face{inset, inset, r.width - 2 * inset, r.height - 2 * inset};
        const float radius = std::max(0.f, face.height / 2);
        if (style != ButtonStyle::plain || accent) {
            glass::Lens lens{r, radius, inset};
            lens.pressure = std::clamp(pressure.value, 0.f, 1.f);
            const bool live = surface && !s.disabled && glass->draw(surface->tile, draw, lens);
            if (!live || accent) {
                p.fill(face, radius, p.brush(accent ? t.accent : t.background, live ? .84f : 1.f));
            }
            if (!live) { p.outline(face, radius, contrast ? p.text(accent) : p.brush(t.border)); }
        }
        p.layer(face, radius, accent ? t.accentForeground : t.foreground);
        const bool plain = style == ButtonStyle::plain && !accent;
        const auto ink = contrast && plain && !s.disabled ? p.brush(colors.text) : p.text(accent);
        label->paint(draw, c.name(), t.fontSize, {12, 0, r.width - 24, r.height}, ink, DWRITE_TEXT_ALIGNMENT_CENTER);
        p.focus(r, r.height / 2);
    });
}
} // namespace composia::liquidglass
