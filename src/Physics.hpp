#pragma once
#include "Glass.hpp"
#include <chrono>

namespace composia::liquidglass::detail {
using layout::Point;
using layout::Size;
using Clock = std::chrono::steady_clock;

// The exact damped oscillator solution between paints. Changing the destination
// retains both the current position and velocity.
struct Spring {
    float value{}, target{}, velocity{};
    Clock::time_point last{};
    bool to(float goal, Clock::time_point now, bool animate, float omega = 16, float damping = .6f);
    bool step(Clock::time_point now, bool animate, float omega = 16, float damping = .6f);
    bool advance(float seconds, float omega, float damping);
};

struct Swell {
    Spring width, height, press;
    Point contact{};
    bool update(bool hover, bool down, Clock::time_point, bool animate, Point at = {});
    Point expansion(Size face) const;
};

struct Knob {
    static constexpr float inset = 22;
    static constexpr float sliderUnit = .154f;
    Spring travel, press;
    float strain{};
    bool update(float value, bool held, bool toggle, float span, Clock::time_point, bool animate,
                bool dragging = false);
    glass::Lens lens(float x, float y, bool toggle) const;
};

} // namespace composia::liquidglass::detail
