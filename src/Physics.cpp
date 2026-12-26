#include "Physics.hpp"
#include <algorithm>
#include <cmath>

namespace composia::liquidglass::detail {
// Adapted from liquid-glass controls/glass/physics.ts. See THIRD_PARTY_NOTICES.md.
bool Spring::step(Clock::time_point now, bool animate, float omega, float damping) {
    const float dt = std::max(0.f, std::chrono::duration<float>(now - last).count());
    last = now;
    if (!animate) {
        value = target;
        velocity = 0;
        return false;
    }
    return advance(dt, omega, damping);
}

bool Spring::advance(float dt, float omega, float damping) {
    const float x = value - target;
    if (damping >= .9995f) {
        const float b = velocity + omega * x, decay = std::exp(-omega * dt);
        value = target + (x + b * dt) * decay;
        velocity = (velocity - omega * b * dt) * decay;
    } else {
        const float rate = omega * damping;
        const float frequency = omega * std::sqrt(1 - damping * damping);
        const float c = std::cos(frequency * dt), s = std::sin(frequency * dt), decay = std::exp(-rate * dt);
        const float v = (velocity + rate * x) / frequency;
        value = target + decay * (x * c + v * s);
        velocity = decay * (frequency * (v * c - x * s) - rate * (x * c + v * s));
    }
    if (std::abs(value - target) < .0005f && std::abs(velocity) < .005f) {
        value = target;
        velocity = 0;
        return false;
    }
    return true;
}

bool Spring::to(float goal, Clock::time_point now, bool animate, float omega, float damping) {
    if (goal != target) {
        step(now, animate, omega, damping);
        target = goal;
    }
    return step(now, animate, omega, damping);
}

bool Swell::update(bool hover, bool down, Clock::time_point now, bool animate, Point at) {
    if (down && press.target == 0) { contact = at; }
    const float goal = hover || down ? 1.f : 0.f;
    const bool x = width.to(goal, now, animate, 17, .42f);
    const bool y = height.to(goal, now, animate, 12, .34f);
    const bool pressed = press.to(down ? 1.f : 0.f, now, animate);
    if (!down && !pressed) { contact = {}; }
    return x || y || pressed;
}

Point Swell::expansion(Size face) const {
    // Each side grows by 8% of the height on hover. Press adds up to
    // another 8% to the whole button, capped at six DIPs per side.
    const float grow = face.height * .08f;
    const float scale = std::min(.04f, 6 / std::max(1.f, face.width)) * std::clamp(press.value, -.12f, 1.15f);
    return {grow * width.value + face.width * scale, grow * height.value + face.height * scale};
}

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

} // namespace composia::liquidglass::detail
