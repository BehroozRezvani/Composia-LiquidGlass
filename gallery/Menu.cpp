#include "Stage.hpp"
#include <algorithm>
#include <cmath>

namespace vista {
namespace {
float smooth(float x) {
    const float t = std::clamp(x, 0.f, 1.f);
    return t * t * (3 - 2 * t);
}

Rect unite(Rect a, Rect b) {
    const float x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.width, b.x + b.width) - x,
            std::max(a.y + a.height, b.y + b.height) - y};
}
}

// Adapted from liquid-glass glass-popup.tsx. See THIRD_PARTY_NOTICES.md.
// Sample the opening in either direction. This keeps an interrupted close
// continuous without retaining any frame history. Times are in seconds.
bool MenuMotion::update(bool expanded, Clock::time_point now, bool animate) {
    constexpr float duration = 53.f / 60; // Last visible frame of the reference opening.
    const float dt = expanded == opening ? std::max(0.f, std::chrono::duration<float>(now - last).count()) : 0;
    last = now;
    opening = expanded;
    if (animate) {
        time = std::clamp(time + dt * (expanded ? 1.f : -26.f / 11), 0.f, duration);
        visibility = std::clamp(visibility + (expanded ? dt : -dt) / .07f, 0.f, 1.f);
    } else {
        time = expanded ? duration : 0;
        visibility = expanded ? 1.f : 0.f;
    }
    if (time == 0 || time == duration) {
        open = visibility = time == 0 ? 0.f : 1.f;
        bridge = 0;
        return expanded != (time == duration);
    }

    // Reproduce the 60 Hz stretch sequence at any refresh rate. The neck
    // initially follows the trigger, then thins and snaps as the panel parts.
    constexpr float release = 2.f / 60, snap = 37.f / 60;
    open = 1 - (1 + 11 * time) * std::exp(-11 * time);
    Spring neck{0, 1};
    neck.advance(std::min(time, release), 28, 1);
    if (time > release) {
        neck.target = 0;
        neck.advance(std::min(time, snap) - release, 5.6f, 1);
        if (time > snap) { neck.advance(time - snap, 16, 1); }
    }
    bridge = std::clamp(neck.value, 0.f, 1.f);
    return true;
}

float MenuMotion::pull() const {
    return bridge * smooth(open / .6f);
}

float MenuMotion::opacity(std::size_t row) const {
    return visibility * smooth((time - .30f - float(row) * .06f) / .22f);
}

glass::Join MenuMotion::shape(Rect anchor, Rect panel) const {
    const float t = open;
    const float b = bridge;
    const float dir = panel.y >= anchor.y ? 1.f : -1.f;
    const float edge = dir > 0 ? anchor.y + anchor.height : anchor.y;
    const float start = dir > 0 ? panel.y : panel.y + panel.height;
    const float end = dir > 0 ? panel.y + panel.height : panel.y;
    const float nearEdge = std::lerp(edge - dir * 6, start - dir * 11 * b, smooth(t / .3f));
    const float farEdge = std::lerp(edge - dir, end, t);
    const float width = std::lerp(anchor.width * .6f, panel.width, t);
    const float height = std::max(1.f, std::abs(farEdge - nearEdge));
    const float center = std::lerp(anchor.x + anchor.width / 2, panel.x + panel.width / 2, t);
    const float softness = 50 * b * smooth(dir * (farEdge - edge) / 90);
    const float hold = pull();
    anchor.x += 1.5f * hold;
    anchor.y += (dir * 6 - 1) * hold;
    anchor.width -= 3 * hold;
    anchor.height += 2 * hold;
    return {anchor, {center - width / 2, (nearEdge + farEdge - height) / 2, width, height},
            std::min({18 * (1 + .8f * b), width / 2, height / 2}), softness,
            anchor.width * (.2f + .4f * b), .45f};
}

void Stage::updateMenu(ScopedSurfaceDraw& draw) {
    const bool expanded = filter->expanded();
    const Rect anchor = filter->viewport_bounds();
    if (expanded && filter->popup().parent()) {
        panel_ = filter->popup().parent()->viewport_bounds();
        list_ = filter->popup().viewport_bounds();
        if (!motion_.opening) { rows_ = {}; }
    }
    const auto bounds = unite(buttonBounds(anchor), panel_);
    // Draw the trigger on the stage so its expanding rim can cross the
    // hit bounds. The open panel's slice belongs to the popup host.
    const auto drawTransition = [&] {
        float top = bounds.y, bottom = bounds.y + bounds.height;
        if (expanded) {
            if (panel_.y >= anchor.y) { bottom = panel_.y; }
            else { top = panel_.y + panel_.height; }
        }
        draw.context()->DrawBitmap(transition_.layer.bitmap(), {bounds.x, top, bounds.x + bounds.width, bottom},
                                   1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                                   D2D1::RectF(0, top - bounds.y, bounds.width, bottom - bounds.y));
        if (!expanded) { closingRows(draw); }
    };

    // A pointer repaint may cover only one slice. Retain both halves at the
    // same moment until the whole visible shape can advance together.
    const auto update = draw.update_bounds();
    const bool complete = update.left <= std::max(0.f, bounds.x) + .01f &&
                          update.top <= std::max(0.f, bounds.y) + .01f &&
                          update.right >= std::min(view_.width, bounds.x + bounds.width) - .01f &&
                          update.bottom >= std::min(view_.height, bounds.y + bounds.height) - .01f;
    // Tab can move focus off the trigger before the first paint.
    const auto* window = host_window();
    const bool keyboard = window && window->focus_visible() && expanded != motion_.opening;
    const bool animate = animate_ && !keyboard && !solid_ && panel_.width > 12 && panel_.height > 12;
    if (joining_ && animate && !complete && transition_.serial == serial_ && bounds == transition_.shape.bounds) {
        request(bounds);
        drawTransition();
        return;
    }

    const bool wasJoining = joining_;
    joining_ = motion_.update(expanded, now_, animate);
    updateButton(draw, *filter, filterSwell_, !expanded && !joining_);
    if (joining_ || (wasJoining && !complete)) { request(bounds); }
    if (!joining_) { return; }

    const auto [gx, gy] = filterSwell_.expansion({anchor.width - 12, anchor.height - 12});
    const Rect body{anchor.x - bounds.x + 6 - gx, anchor.y - bounds.y + 6 - gy,
                    anchor.width - 12 + 2 * gx, anchor.height - 12 + 2 * gy};
    const Rect panel{panel_.x - bounds.x + 6, panel_.y - bounds.y + 6, panel_.width - 12, panel_.height - 12};
    glass::Lens spec{bounds, body.height / 2};
    spec.join = motion_.shape(body, panel);
    spec.radius = spec.join.anchor.height / 2;
    const auto panelLight = light(panel_);
    spec.join.lightX = panelLight.x;
    spec.join.lightY = panelLight.y;
    spec.tint = .38f;
    spec.pressure = filterSwell_.press.value;
    spec.contactX = filterSwell_.contact.x;
    spec.contactY = filterSwell_.contact.y;
    illuminate(spec, anchor);
    renderTile(transition_, spec);
    drawTransition();
}

// The trigger and popup host have separate clips, but sample a single image.
// Painting the panel in the host keeps it above the rest of the controls.
void Stage::menuSlice(ScopedSurfaceDraw& draw, Rect rect) {
    const auto b = transition_.shape.bounds;
    const float x = rect.x - b.x, y = rect.y - b.y;
    draw.context()->DrawBitmap(transition_.layer.bitmap(), {0, 0, rect.width, rect.height}, 1,
                               D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,
                               D2D1::RectF(x, y, x + rect.width, y + rect.height));
}
} // namespace vista
