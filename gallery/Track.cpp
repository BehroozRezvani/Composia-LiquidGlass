#include "Stage.hpp"
#include <algorithm>
#include <cmath>

namespace vista {
// Control physics adapted from liquid-glass. See THIRD_PARTY_NOTICES.md.
// The Composia value and hit region never lag behind this visual spring.
bool Knob::update(float value, bool held, bool toggle, float span, Clock::time_point now, bool animate,
                  bool dragging) {
    if (travel.last == Clock::time_point{}) {
        travel.value = travel.target = value;
        travel.last = now;
    }
    const float dt = std::chrono::duration<float>(now - travel.last).count();
    // While grabbed, follow the latest sample without overshooting the finger.
    // Releasing carries the velocity into the usual spring towards the chosen end.
    bool moving;
    if (dragging) {
        // A stationary hold can go seconds without a paint. Only credit the
        // new sample with one frame of motion when starting from rest.
        if (travel.value == travel.target && travel.velocity == 0) {
            travel.last = std::max(travel.last, now - std::chrono::milliseconds(16));
        }
        travel.target = value;
        moving = travel.step(now, animate, 40, 1);
    } else {
        moving = toggle ? travel.to(value, now, animate, 15, .7f) : travel.to(value, now, animate, 30, 1);
    }
    // A new spring target takes effect from this sample. Release at the
    // position we just reached so the next interval already shrinks the knob.
    const float remaining = value > .5f ? value - travel.value : travel.value - value;
    const bool crossing = toggle && !dragging && animate && remaining > .08f;
    const bool pressing = press.to(held || crossing ? 1.f : 0.f, now, animate);
    const float speed = travel.velocity * span / sliderUnit;
    const float stretch = std::clamp(speed * .00009f, -.04f, .04f);
    strain = toggle || !animate ? 0 : std::lerp(strain, stretch, std::clamp(dt * 18, 0.f, 1.f));
    if (std::abs(strain) < .0001f) { strain = 0; }
    return moving || pressing || strain != 0;
}

glass::Lens Knob::lens(float x, float y, bool toggle) const {
    const float p = std::clamp(press.value, -.12f, 1.15f);
    const float clear = std::clamp(p, 0.f, 1.f);
    const float stretch = std::abs(strain);
    // Keep the maximum deformed size inside the fixed 44 DIP tile.
    const float knob = .30f * (1 + .55f * p);
    const float w = toggle ? 81 * knob : sliderUnit * std::lerp(132.f, 245.f, p) * (1 + stretch);
    const float h = toggle ? 51 * knob : sliderUnit * std::lerp(68.f, 120.f, p) * (1 - .45f * stretch);
    const float unit = toggle ? .30f * 51 * 1.55f / 120 : sliderUnit;
    const float pull = unit * std::lerp(6.f, 37.f, clear) * std::lerp(.06f, 1.f, clear);
    glass::Lens spec{{x - 22, y - 20, 44, 40}, h / 2, 20 - h / 2};
    spec.material = glass::Material::thumb;
    spec.lightMix = 0;
    spec.widening = (w - h) / 2 - 2;
    spec.pressure = clear;
    spec.depth = pull;
    return spec;
}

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
