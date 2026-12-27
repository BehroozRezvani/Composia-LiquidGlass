#pragma once
#include "Glass.hpp"
#include <composia/LiquidGlass.hpp>
#include <list>
#include <vector>

namespace composia::liquidglass::detail {

// Each renderer owns its registration and textures. Removing a renderer
// releases both, including when a list recycles a row.
class Backdrop {
public:
    struct Tile { glass::Layer output; };
    struct Face {
        explicit Face(const controls::Control& c) : owner(c) {}
        const controls::Control& owner;
        bool active{true};
        Tile tile;
    };
    Backdrop(Material, bool dark);
    std::shared_ptr<Face> attach(const controls::Control&);
    layout::Rect expand(const Element& root, layout::Rect dirty);
    bool draw(Tile&, ScopedSurfaceDraw&, glass::Lens);
    // Most recently reused source, borrowed until the next paint.
    ID2D1Bitmap1* cached_source() const noexcept {
        return sources_.empty() ? nullptr : sources_.front().layer.bitmap();
    }
private:
    glass::Material material_;
    bool dark_;
    glass::Renderer renderer_;
    std::vector<std::weak_ptr<Face>> faces_;
    struct Source {
        UINT width, height;
        std::uint64_t bytes;
        glass::Layer layer;
    };
    std::list<Source> sources_;
    std::uint64_t bytes_{};
    glass::Layer& source(UINT width, UINT height, glass::Layer& temporary);
};

struct Paint;
void slider_surface(const Paint&, const glass::Lens&);
void draw_switch(controls::Toggle&, const Theme&, std::shared_ptr<Backdrop>, bool switchOnly);
} // namespace composia::liquidglass::detail
