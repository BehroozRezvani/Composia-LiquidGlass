#pragma once

#include <composia/GraphicsDevice.hpp>
#include <composia/Layout.hpp>
#include <cstdint>
#include <functional>

namespace glass {

enum class Material : std::uint32_t { liquid, hybrid, frosted, clear, thumb };

// Optional second shape for a menu. Both rectangles are in tile-local DIPs.
// A zero-width anchor leaves the standard single lens in place.
struct Join {
    composia::layout::Rect anchor{}, panel{};
    float radius{}, softness{}, neck{}, tint{};
    float lightX{}, lightY{}; // Normalized pointer offset within the resting panel.
    bool operator==(const Join&) const = default;
};

// Bounds and radii are DIPs. The source rectangle includes room for a soft shadow.
struct Lens {
    composia::layout::Rect bounds;
    // Depth scales the bend, or gives the absolute pull in DIPs for a thumb.
    // Blur scales the base mip level before lens size and DPI adjustments.
    float radius{}, inset{6}, depth{1}, blur{1};
    float lightX{-.5f}, lightY{-.8f}, pressure{}, tint{};
    // Widen the optical shape inside its tile, keeping the allocation stable.
    float widening{};
    // The sign of tint selects the light or dark face. Liquid also uses
    // its magnitude as coverage, with negative values tinting towards black.
    Material material{Material::liquid};
    float frost{10}; // Standard deviation in DIPs.
    float lightMix{1};
    Join join{};
    float contactX{}, contactY{}; // Press location relative to the lens center, in DIPs.
    float reflection{1};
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
    bool mipmaps_{};
    ID3D11Device5* device_{}; // Held alive by the texture views.
    wil::com_ptr<ID3D11RenderTargetView> target_;
    wil::com_ptr<ID3D11ShaderResourceView> view_;
    wil::com_ptr<ID2D1Bitmap1> bitmap_;
};

class Renderer {
public:
    // UI thread only. The graphics device outlives this renderer. Redraw the
    // backdrop on device replacement before using it as the input to a lens.
    explicit Renderer(composia::GraphicsDevice& device) : device_(&device) {}
    // A theme can outlive a window. Bind to the current draw's device on capture.
    Renderer() = default;
    // During a draw, copy opaque pixels already painted outside any open layer.
    // Include the atlas offset in pixels. Unsupported targets return false without
    // changing the image. Recapture after device replacement before refracting.
    bool capture(Layer&, ID2D1DeviceContext&, D2D1_RECT_U pixels);
    // Supply an opaque image for refraction. Leave the drawing state balanced
    // and do not nest paints. The transform and DPI reset before every paint.
    // Build a shared mip chain for glass. Skip it for artwork used only by Direct2D.
    void paint(Layer&, composia::layout::Size, float scale,
               const std::function<void(ID2D1DeviceContext&)>&, bool mipmaps = true);
    void refract(Layer& output, const Layer& source, Lens);
private:
    void prepare(Layer&, composia::layout::Size, float scale, bool mipmaps);
    void initialize();
    void bind(ID2D1Device*, ID3D11Device5*);
    void allocate(Layer&, UINT width, UINT height, float scale, bool mipmaps);
    composia::GraphicsDevice* device_{};
    wil::com_ptr<ID2D1Device> owner_;
    wil::com_ptr<ID3D11Device5> d3d_;
    wil::com_ptr<ID3D11DeviceContext> immediate_;
    wil::com_ptr<ID2D1DeviceContext> canvas_;
    wil::com_ptr<ID3D11DeviceContext> commands_;
    wil::com_ptr<ID3D11VertexShader> vertex_;
    wil::com_ptr<ID3D11PixelShader> lens_;
    wil::com_ptr<ID3D11SamplerState> sampler_;
    wil::com_ptr<ID3D11Buffer> constants_;
};

} // namespace glass
