#include "Stage.hpp"
#include <algorithm>
#include <cmath>

namespace vista {
void Stage::track(ScopedSurfaceDraw& draw, const ui::Control& control, ui::State state, Track& track,
                  float position) {
    const Element* frame = &control == brightness.get() ? control.parent() : &control;
    const auto b = frame->bounds();
    const float w = b.width, h = b.height, y = h * .5f;
    if (track.press.to(state.pressed ? 1.f : state.hovered ? .32f : 0, now_, animate_, 33, .758f)) {
        request(frame->viewport_bounds());
    }
    const float press = std::clamp(track.press.value, 0.f, 1.f);
    const auto& a = app_.appearance();
    const bool toggle = &control == night.get();
    const float x = std::lerp(22.f, w - 22.f, position);
    const D2D1_ROUNDED_RECT channel = toggle ? D2D1_ROUNDED_RECT{{6, y - 15, w - 6, y + 15}, 15, 15}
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
        // Draw the track over the already refracted toolbar. It is itself the
        // backdrop for the thumb, so the ink moves through the bevel.
        const Rect rect{x - 22, y - 20, 44, 40};
        if (track.revision != bar_.revision || position != track.position || press != track.pressure) {
            glass_.paint(track.base, {w, h}, scale_, [&](ID2D1DeviceContext& base) {
                base.DrawBitmap(bar_.layer.bitmap(), {0, 0, w, h}, 1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                                D2D1::RectF(b.x, b.y, b.x + w, b.y + h));
                wil::com_ptr<ID2D1SolidColorBrush> ink;
                THROW_IF_FAILED(base.CreateSolidColorBrush(D2D1::ColorF(0x080f29, .46f), ink.put()));
                base.FillRoundedRectangle(channel, ink.get());
                ink->SetColor(toggle ? D2D1::ColorF(0x30d158, position) : D2D1::ColorF(0xf7fbff));
                base.FillRoundedRectangle(filled, ink.get());
            });
            const float stretch = toggle ? std::sin(position * 3.14159265f) : 0;
            const float rx = (toggle ? 13.f : 16.f) + 2 * press + 5 * stretch;
            const float ry = toggle ? 13 + press - 1.8f * stretch : 11 + 3 * press;
            glass_.refract(track.thumb, track.base,
                           {rect, ry, 20 - ry, 1.15f, .32f, -.5f, -1, press, toggle ? .46f : .19f, rx - ry - 2,
                            glass::Material::liquid, 10, 0});
            track.revision = bar_.revision;
            track.position = position;
            track.pressure = press;
        }
        dc->DrawBitmap(track.base.bitmap(), {0, 0, w, h});
        dc->DrawBitmap(track.thumb.bitmap(), {rect.x, rect.y, rect.x + rect.width, rect.y + rect.height});
    }
    focus(draw, {w, h}, state);
}
} // namespace vista
