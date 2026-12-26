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
bool MenuMotion::update(bool expanded, Clock::time_point now, bool animate) {
    const bool changed = expanded != (open.target == 1);
    const float dt = changed ? 0 : std::chrono::duration<float>(now - open.last).count();
    const bool moving = expanded ? open.to(1, now, animate, 11, 1) : open.to(0, now, animate, 26, .7f);
    const bool attached = !expanded || open.value < .1f;
    const float speed = attached ? 28.f : bridge.value < .4f ? 16.f : 5.6f;
    bool joining = bridge.to(attached ? 1.f : 0.f, now, animate, speed, 1);
    if (!expanded && !moving) {
        bridge = {1, 1, 0, now};
        joining = false;
    }
    if (!expanded || open.value < .85f) {
        reveal = 0;
    } else {
        reveal = animate ? std::min(.4f, reveal + dt) : .4f;
    }
    return moving || joining || (expanded && reveal < .4f);
}

float MenuMotion::opacity(std::size_t row) const {
    return smooth((reveal - float(row) * .06f) / .22f);
}

glass::Join MenuMotion::shape(Rect anchor, Rect panel) const {
    const float t = std::clamp(open.value, 0.f, 1.f);
    const float b = std::clamp(bridge.value, 0.f, 1.f);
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
    return {anchor, {center - width / 2, (nearEdge + farEdge - height) / 2, width, height},
            std::min({18 * (1 + .8f * b), width / 2, height / 2}), softness,
            anchor.width * (.2f + .4f * b), .45f};
}

void Stage::updateMenu(ScopedSurfaceDraw& draw) {
    const auto state = filter->state();
    const bool expanded = filter->expanded();
    const Rect anchor = filter->viewport_bounds();
    if (expanded && filter->popup().parent()) {
        panel_ = filter->popup().parent()->viewport_bounds();
    }
    const auto bounds = unite(anchor, panel_);
    const auto drawClosing = [&] {
        if (!expanded) {
            draw.context()->DrawBitmap(transition_.layer.bitmap(),
                                       {bounds.x, bounds.y, bounds.x + bounds.width, bounds.y + bounds.height});
        }
    };

    // A pointer repaint may cover only one slice. Retain both halves at the
    // same moment until the whole visible shape can advance together.
    const auto update = draw.update_bounds();
    const bool complete = update.left <= std::max(0.f, bounds.x) + .01f &&
                          update.top <= std::max(0.f, bounds.y) + .01f &&
                          update.right >= std::min(view_.width, bounds.x + bounds.width) - .01f &&
                          update.bottom >= std::min(view_.height, bounds.y + bounds.height) - .01f;
    const bool animate = animate_ && !solid_ && panel_.width > 12 && panel_.height > 12;
    if (joining_ && animate && !complete && transition_.serial == serial_ && bounds == transition_.shape.bounds) {
        request(bounds);
        drawClosing();
        return;
    }

    if (filterSwell_.update(state.hovered, state.pressed || expanded, now_, animate_, contact(anchor, state))) {
        request(anchor);
    }
    const bool wasJoining = joining_;
    joining_ = motion_.update(expanded, now_, animate);
    if (joining_ || (wasJoining && !complete)) { request(bounds); }
    if (!joining_) { return; }

    const auto [gx, gy] = filterSwell_.expansion();
    const Rect body{anchor.x - bounds.x + 6 - gx, anchor.y - bounds.y + 6 - gy,
                    anchor.width - 12 + 2 * gx, anchor.height - 12 + 2 * gy};
    const Rect panel{panel_.x - bounds.x + 6, panel_.y - bounds.y + 6, panel_.width - 12, panel_.height - 12};
    glass::Lens spec{bounds, body.height / 2};
    spec.join = motion_.shape(body, panel);
    const auto panelLight = light(panel_);
    spec.join.lightX = panelLight.x;
    spec.join.lightY = panelLight.y;
    spec.tint = .38f;
    spec.pressure = filterSwell_.press.value;
    spec.contactX = filterSwell_.contact.x;
    spec.contactY = filterSwell_.contact.y;
    illuminate(spec, anchor);
    renderTile(transition_, spec);
    drawClosing();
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
