#include "Backdrop.hpp"
#include "Drawing.hpp"
#include "Motion.hpp"
#include "Physics.hpp"
#include <composia/ElementAccessibility.hpp>
#include <algorithm>

namespace composia::liquidglass {
namespace detail {
namespace {
bool step(Knob& knob, float value, bool held, bool toggle, float travel, const Frame& frame, bool dragging = false) {
    const bool moving = knob.update(value, held, toggle, travel, frame.now, frame.enabled, dragging);
    // A pressure spring can briefly rebound above zero after release.
    // End it at the first crossing so a flat thumb stays at rest.
    if (knob.press.target == 0 && knob.press.value <= 0) {
        knob.press.value = knob.press.velocity = 0;
    }
    return moving;
}
}

// At rest the glass shader can sleep. Fade the thin edge over the
// expanding lens until its own lit rim takes over.
void slider_surface(const Paint& p, const glass::Lens& lens) {
    if (lens.pressure >= 1) { return; }
    const auto r = lens.bounds;
    const float side = lens.inset - lens.widening;
    const Rect body{r.x + side, r.y + lens.inset, r.width - 2 * side, r.height - 2 * lens.inset};
    if (lens.pressure == 0) { p.fill(body, lens.radius, p.brush(0xffffff)); }
    p.outline(body, lens.radius, p.brush(p.colors.secondary, .85f * (1 - lens.pressure)));
}

void draw_switch(controls::Toggle& control, const Theme& theme, std::shared_ptr<Backdrop> glass, bool switchOnly) {
    constexpr float width = 66;
    constexpr float travel = width - 2 * Knob::inset;
    control.set_drag_travel(travel);
    auto label = Label::attach(control, theme.tokens().fontSize, width + 4, 44);
    if (switchOnly) {
        control.set_label_measure([](std::wstring_view) { return layout::Size{width, 44}; });
    }
    const auto face = glass ? glass->attach(control) : nullptr;
    if (face) { face->active = false; }
    control.set_renderer([face, &control, label, switchOnly, glass, colors = theme.colors(), contrast = theme.high_contrast(),
                          motion = Motion{theme.animations()}, knob = Knob{}]
        (ScopedSurfaceDraw& draw, const controls::Control& c, State s, const StyleTokens& t) mutable {
        const Paint p{draw, t, s, colors, contrast};
        const auto r = bounds(c);
        const float left = switchOnly ? (r.width - width) / 2 : 0;
        const float y = r.height / 2;
        const auto drag = control.drag_position();
        auto f = motion.frame();
        if (step(knob, drag.value_or(s.checked ? 1.f : 0.f), s.pressed, true, travel, f, drag.has_value())) {
            motion.request([&control] { control.invalidate(); });
        }
        const float pos = std::clamp(knob.travel.value, 0.f, 1.f);
        const bool on = pos > .5f;
        const float x = left + Knob::inset + travel * knob.travel.value;
        const Rect track{left + 9, y - 10, 48, 20};
        p.fill(track, 10, p.brush(contrast ? t.background : colors.track));
        if (!s.disabled) {
            if (contrast) {
                if (on) { p.fill(track, 10, p.accent()); }
            } else {
                p.fill(track, 10, p.brush(0x30d158, pos));
            }
        }
        if (face) { face->active = knob.press.value > 0 || knob.press.target > 0; }
        if (face && !s.disabled && knob.press.value <= 0) {
            p.fill({x - 12.15f, y - 7.65f, 24.3f, 15.3f}, 7.65f, p.brush(0xffffff));
        } else if (!face || s.disabled || !glass->draw(face->tile, draw, knob.lens(x, y, true))) {
            p.outline(track, 10, contrast || s.disabled ? p.text() : p.brush(t.border), 1);
            p.fill({x - 11, y - 9, 22, 18}, 9, contrast ? p.text(on) : p.brush(0xffffff));
            p.outline({x - 11, y - 9, 22, 18}, 9, p.brush(s.disabled ? t.disabled : t.border));
        }
        if (!switchOnly) {
            const auto ink = contrast && !s.disabled ? p.brush(colors.text) : p.text();
            label->paint(draw, c.name(), t.fontSize, {width, 0, r.width - width - 4, r.height}, ink);
        }
        p.focus(r, 16);
    });
}
}

void Theme::apply(controls::Slider& slider) const {
    using namespace detail;
    slider.set_tokens(tokens_);
    slider.set_label_measure([](std::wstring_view) { return layout::Size{44, 44}; });
    const auto face = backdrop_ ? backdrop_->attach(slider) : nullptr;
    if (face) { face->active = false; }
    slider.set_renderer([face, &slider, glass = backdrop_, colors = colors_, contrast = contrast_,
                         motion = Motion{animations_}, knob = Knob{}]
        (ScopedSurfaceDraw& draw, const controls::Control& c, State s, const StyleTokens& t) mutable {
        const Paint p{draw, t, s, colors, contrast};
        const auto r = bounds(c);
        const bool vertical = slider.axis() == layout::Axis::vertical;
        const auto& range = std::get<ElementAccessibility::RangeValue>(c.accessibility()->value);
        const double span = range.maximum - range.minimum;
        const float value = span > 0 ? float((range.value - range.minimum) / span) : 0;
        const float length = vertical ? r.height : r.width;
        const float center = (vertical ? r.width : r.height) / 2;
        const auto f = motion.frame();
        if (step(knob, vertical ? 1 - value : value, s.pressed, false, length, f)) {
            motion.request([&slider] { slider.invalidate(); });
        }
        const float pressure = std::clamp(knob.press.value, 0.f, 1.15f);
        // The expanding thumb needs more room at the ends. The rail stays fixed.
        const float inset = std::min(vertical ? 10.f : 11.f, length / 2);
        const float clearance = face && !s.disabled && !vertical
            ? std::min(inset + 10 * pressure, length / 2) : inset;
        const float position = length * knob.travel.value;
        const float at = std::clamp(position, clearance, length - clearance);
        const float fill = std::clamp(position, inset, length - inset);
        const auto segment = [&](float from, float to) {
            return vertical ? Rect{center - 3, from, 6, to - from}
                            : Rect{from, center - 3, to - from, 6};
        };
        const auto track = segment(inset, length - inset);
        p.fill(track, 3, p.brush(contrast ? colors.window : colors.track));
        if (contrast) { p.outline(track, 3, p.brush(s.disabled ? t.disabled : colors.text)); }
        p.fill(vertical ? segment(fill, length - inset) : segment(inset, fill), 3, p.accent());
        const float x = vertical ? center : at, y = vertical ? at : center;
        if (face) { face->active = pressure > 0 || knob.press.target > 0; }
        const auto lens = knob.lens(x, y, false);
        if (face && !s.disabled && (pressure == 0 || glass->draw(face->tile, draw, lens))) {
            slider_surface(p, lens);
        } else {
            const Rect thumb{x - 10, y - 8, 20, 16};
            p.fill(thumb, 8, p.brush(contrast ? t.background : 0xffffff));
            p.outline(thumb, 8, contrast ? p.text() : p.brush(t.border));
        }
        p.focus(r, 12);
    });
}
} // namespace composia::liquidglass
