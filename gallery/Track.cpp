#include "Stage.hpp"
#include <algorithm>
#include <cmath>

namespace vista {
void Stage::track(ScopedSurfaceDraw& draw, const ui::Control& control, ui::State state, Track& track,
                  float position) {
    const bool toggle = &control == night.get();
    const Element* frame = toggle ? &control : control.parent();
    const auto b = frame->bounds();
    const float w = b.width, h = b.height, y = h * .5f;
    const auto drag = toggle ? night->drag_position() : std::nullopt;
    if (track.knob.update(drag.value_or(position), state.pressed, toggle, w - 2 * Knob::inset, now_,
                          animate_ && !solid_, drag.has_value())) {
        request(frame->viewport_bounds());
    }
    const auto& a = app_.appearance();
    const float displayed = track.knob.travel.value;
    const float x = std::lerp(Knob::inset, w - Knob::inset, displayed);
    const D2D1_ROUNDED_RECT channel = toggle ? D2D1_ROUNDED_RECT{{9, y - 10, w - 9, y + 10}, 10, 10}
                                             : D2D1_ROUNDED_RECT{{20, y - 3, w - 20, y + 3}, 3, 3};
    const D2D1_ROUNDED_RECT filled =
        toggle ? channel : D2D1_ROUNDED_RECT{{20, y - 3, std::max(20.f, x), y + 3}, 3, 3};
    auto* dc = draw.context().get();
    if (solid_) {
        const unsigned active = a.highContrast ? a.colors.highlight : 0x489dff;
        const unsigned face = a.highContrast ? a.colors.buttonText : 0xffffff;
        dc->FillRoundedRectangle(channel, draw.solid_brush(a.highContrast ? face : 0x757684));
        if (!toggle || night->checked()) {
            dc->FillRoundedRectangle(filled, draw.solid_brush(active));
        }
        dc->FillEllipse({{x, y}, 13, 13}, draw.solid_brush(face));
        dc->DrawEllipse({{x, y}, 13, 13}, draw.solid_brush(active), 2);
    } else {
        // Only the thumb changes while pressing in place. Retain the track
        // and its mip chain until its position or the toolbar changes.
        const bool repaint = track.revision != bar_.revision || displayed != track.position;
        if (repaint) {
            glass_.paint(track.base, {w, h}, scale_, [&](ID2D1DeviceContext& base) {
                base.DrawBitmap(bar_.layer.bitmap(), {0, 0, w, h}, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                                D2D1::RectF(b.x, b.y, b.x + w, b.y + h));
                wil::com_ptr<ID2D1SolidColorBrush> ink;
                THROW_IF_FAILED(base.CreateSolidColorBrush(D2D1::ColorF(0x080f29, .46f), ink.put()));
                base.FillRoundedRectangle(channel, ink.get());
                ink->SetColor(toggle ? D2D1::ColorF(0x30d158, std::clamp(displayed, 0.f, 1.f))
                                     : D2D1::ColorF(0x0a84ff));
                base.FillRoundedRectangle(filled, ink.get());
            });
            track.revision = bar_.revision;
            track.position = displayed;
        }
        const auto spec = track.knob.lens(x, y, toggle);
        if (repaint || !(track.shape == spec)) {
            glass_.refract(track.thumb, track.base, spec);
            track.shape = spec;
        }
        const auto rect = spec.bounds;
        dc->DrawBitmap(track.base.bitmap(), {0, 0, w, h});
        dc->DrawBitmap(track.thumb.bitmap(), {rect.x, rect.y, rect.x + rect.width, rect.y + rect.height});
    }
    focus(draw, {w, h}, state);
}
} // namespace vista
