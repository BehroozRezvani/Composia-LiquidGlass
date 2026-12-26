#include "Backdrop.hpp"
#include <composia/Controls.hpp>
#include <composia/ScopedSurfaceDraw.hpp>
#include <algorithm>
#include <cmath>

namespace composia::liquidglass::detail {
namespace {
using layout::Rect;
constexpr float margin = 96; // Maximum reflection reach, in DIPs.

bool overlaps(Rect a, Rect b) {
    return a.x < b.x + b.width && b.x < a.x + a.width &&
           a.y < b.y + b.height && b.y < a.y + a.height;
}

Rect joined(Rect a, Rect b) {
    const float x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.width, b.x + b.width) - x,
            std::max(a.y + a.height, b.y + b.height) - y};
}

struct Footprint {
    Rect face, source;
};

void add_effect(std::vector<Footprint>& effects, const Element& control, Rect viewport) {
    const auto face = control.viewport_bounds(true);
    if (face.width <= 0 || face.height <= 0) { return; }
    // Include rounding of both the atlas origin and destination edges.
    const float pad = margin + 2;
    const auto r = control.viewport_bounds();
    const float w = std::min(viewport.width, r.width + 2 * pad);
    const float h = std::min(viewport.height, r.height + 2 * pad);
    const float x = std::clamp(r.x - pad, 0.f, viewport.width - w);
    const float y = std::clamp(r.y - pad, 0.f, viewport.height - h);
    effects.push_back({face, {x, y, w, h}});
}
}

std::shared_ptr<Backdrop::Face> Backdrop::attach(const controls::Control& owner) {
    // Also bound stale entries during bulk row replacement without a paint.
    if (faces_.size() == faces_.capacity()) {
        std::erase_if(faces_, [](const auto& entry) { return entry.expired(); });
    }
    auto face = std::make_shared<Face>(owner);
    faces_.push_back(face);
    return face;
}

Rect Backdrop::expand(const Element& root, Rect dirty) {
    std::vector<Footprint> effects;
    std::erase_if(faces_, [](const auto& entry) { return entry.expired(); });
    for (const auto& weak : faces_) {
        auto face = weak.lock();
        if (!face || (!face->active && !face->owner.state().pressed) || !face->owner.enabled()) { continue; }
        const Element* top = &face->owner;
        while (top->parent()) { top = top->parent(); }
        if (top != &root) { continue; }
        add_effect(effects, face->owner, root.bounds());
        const auto* picker = dynamic_cast<const controls::Picker*>(&face->owner);
        if (picker && picker->expanded() && picker->popup().parent() &&
            (!picker->popup_window() || !picker->popup_window()->is_open())) {
            add_effect(effects, *picker->popup().parent(), root.bounds());
        }
    }

    // An update visiting even part of another lens must supply its whole
    // input. Remove each satisfied dependency, so chains always terminate.
    const auto original = dirty;
    for (;;) {
        const auto count = effects.size();
        std::erase_if(effects, [&](const Footprint& effect) {
            if (!overlaps(original, effect.source) && !overlaps(dirty, effect.face)) { return false; }
            dirty = joined(dirty, effect.source);
            return true;
        });
        if (effects.size() == count) { return dirty; }
    }
}

Backdrop::Backdrop(Material material, bool dark) : material_(glass::Material::hybrid), dark_(dark) {
    if (material == Material::liquid) { material_ = glass::Material::liquid; }
    if (material == Material::clear) { material_ = glass::Material::clear; }
    if (material == Material::frosted) { material_ = glass::Material::frosted; }
}

glass::Layer& Backdrop::source(UINT width, UINT height, glass::Layer& temporary) {
    // A lens consumes its source immediately. Share the mip chains, keeping
    // recent sizes within 16 MiB. Oversized images live for just this draw.
    constexpr std::uint64_t budget = 16 * 1024 * 1024;
    for (auto i = sources_.begin(); i != sources_.end(); ++i) {
        if (i->width == width && i->height == height) {
            sources_.splice(sources_.begin(), sources_, i);
            return sources_.front().layer;
        }
    }
    std::uint64_t bytes{};
    for (auto w = width, h = height;; w = std::max(1u, w / 2), h = std::max(1u, h / 2)) {
        bytes += 4ull * w * h;
        if (w == 1 && h == 1) { break; }
    }
    if (bytes > budget) { return temporary; }
    while (bytes_ + bytes > budget) {
        bytes_ -= sources_.back().bytes;
        sources_.pop_back();
    }
    sources_.push_front({width, height, bytes, {}});
    bytes_ += bytes;
    return sources_.front().layer;
}

bool Backdrop::draw(Tile& tile, ScopedSurfaceDraw& draw, glass::Lens spec) {
    const auto r = spec.bounds;
    if (r.width < 2 || r.height < 2) { return false; }
    auto* dc = draw.context().get();
    float dpi, unused;
    dc->GetDpi(&dpi, &unused);
    const float scale = dpi / 96;
    D2D1_MATRIX_3X2_F m;
    dc->GetTransform(&m);
    if (m._11 != 1 || m._22 != 1 || m._12 != 0 || m._21 != 0) { return false; }
    const auto update = draw.update_bounds();
    const auto [x, y] = draw.update_offset();
    const long endX = x + std::lround((update.right - update.left) * scale);
    const long endY = y + std::lround((update.bottom - update.top) * scale);
    const float left = m._31 + r.x, top = m._32 + r.y;
    // The update can move within the composition atlas on every BeginDraw.
    // Slide a fixed-size patch at the window edges. Clipping its width to
    // each position of a moving thumb would require a new texture per frame.
    const long w = std::min(endX - x, std::lround((r.width + 2 * margin) * scale));
    const long h = std::min(endY - y, std::lround((r.height + 2 * margin) * scale));
    if (w <= 0 || h <= 0) { return false; }
    const long l = std::clamp(std::lround((left - margin) * scale), x, endX - w);
    const long t = std::clamp(std::lround((top - margin) * scale), y, endY - h);
    if (l < 0 || t < 0) { return false; }
    glass::Layer temporary;
    auto& patch = source(UINT(w), UINT(h), temporary);
    if (!renderer_.capture(patch, *dc, {UINT(l), UINT(t), UINT(l + w), UINT(t + h)})) {
        return false;
    }
    spec.bounds.x = left - l / scale;
    spec.bounds.y = top - t / scale;
    if (spec.material != glass::Material::thumb) {
        spec.material = material_;
        spec.tint = dark_ ? -.68f : .55f;
    }
    renderer_.refract(tile.output, patch, spec);
    dc->DrawBitmap(tile.output.bitmap(), {r.x, r.y, r.x + r.width, r.y + r.height},
                   1, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR, D2D1::RectF(0, 0, r.width, r.height));
    return true;
}
} // namespace composia::liquidglass::detail
