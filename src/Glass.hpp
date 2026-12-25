#pragma once

#include <composia/GraphicsDevice.hpp>
#include <composia/Layout.hpp>
#include <functional>

namespace glass {

// Bounds and radii are DIPs. The source rectangle includes room for a soft shadow.
struct Lens {
    composia::layout::Rect bounds;
    float radius{}, inset{6}, depth{1}, blur{1};
    float lightX{-.5f}, lightY{-.8f}, pressure{}, tint{};
    // Widen the optical shape inside its tile, keeping the allocation stable.
    float widening{};
    bool operator==(const Lens&) const = default;
};

// A reusable offscreen image. Keep one per independently drawn layer. A bitmap
// returned from a render is borrowed until the next render into that layer.
class Layer {
public:
    Layer() = default;
    Layer(Layer&&) = default;
    Layer& operator=(Layer&&) = default;
    ID2D1Bitmap1* bitmap() const noexcept { return bitmap_.get(); }
private:
    friend class Renderer;
    ID3D11Device5* device_{}; // Held alive by the texture views.
    wil::com_ptr<ID3D11RenderTargetView> target_;
    wil::com_ptr<ID3D11ShaderResourceView> view_;
    wil::com_ptr<ID2D1Bitmap1> bitmap_;
};

class Renderer {
public:
    // UI thread only. The graphics device outlives this renderer. Redraw the
    // backdrop on device replacement before using it as the input to a lens.
    explicit Renderer(composia::GraphicsDevice& device) : device_(device) {}
    // Supply an opaque image for refraction. Leave the drawing state balanced
    // and do not nest paints. The transform and DPI reset before every paint.
    void paint(Layer&, composia::layout::Size, float scale, const std::function<void(ID2D1DeviceContext&)>&);
    void refract(Layer& output, const Layer& source, Lens);
private:
    void prepare(Layer&, composia::layout::Size, float scale);
    void initialize();
    composia::GraphicsDevice& device_;
    wil::com_ptr<ID2D1DeviceContext> canvas_;
    wil::com_ptr<ID3D11DeviceContext> commands_;
    wil::com_ptr<ID3D11VertexShader> vertex_;
    wil::com_ptr<ID3D11PixelShader> lens_;
    wil::com_ptr<ID3D11SamplerState> sampler_;
    wil::com_ptr<ID3D11Buffer> constants_;
    std::uint64_t generation_{};
};

} // namespace glass
