#include "Glass.hpp"
#include "vertex.h"
#include "lens.h"
#include <cmath>

namespace glass {
using namespace composia;

namespace {
struct alignas(16) Constants {
    Lens lens;
    float scale, dx, dy;
};
static_assert(sizeof(Constants) == 144);

}

void Renderer::initialize() {
    if (generation_ == device_.generation()) { return; }
    auto* d3d = device_.d3d_device().get();
    THROW_IF_FAILED(device_.d2d_device()->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, canvas_.put()));
    THROW_IF_FAILED(d3d->CreateDeferredContext(0, commands_.put()));
    THROW_IF_FAILED(d3d->CreateVertexShader(vertexCode, sizeof(vertexCode), nullptr, vertex_.put()));
    THROW_IF_FAILED(d3d->CreatePixelShader(lensCode, sizeof(lensCode), nullptr, lens_.put()));
    CD3D11_SAMPLER_DESC clamp{D3D11_DEFAULT};
    THROW_IF_FAILED(d3d->CreateSamplerState(&clamp, sampler_.put()));
    CD3D11_BUFFER_DESC buffer{sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER};
    THROW_IF_FAILED(d3d->CreateBuffer(&buffer, nullptr, constants_.put()));
    generation_ = device_.generation();
}

void Renderer::prepare(Layer& layer, layout::Size size, float scale, bool mipmaps) {
    initialize();
    const float w = std::ceil(size.width * scale), h = std::ceil(size.height * scale);
    THROW_HR_IF(E_INVALIDARG, !(scale > 0 && w > 0 && h > 0 &&
        w <= D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION && h <= D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION));
    const auto width = static_cast<UINT>(w), height = static_cast<UINT>(h);
    auto* d3d = device_.d3d_device().get();
    if (layer.bitmap_ && layer.device_ == d3d && layer.mipmaps_ == mipmaps) {
        const auto pixels = layer.bitmap_->GetPixelSize();
        float dpi, unused;
        layer.bitmap_->GetDpi(&dpi, &unused);
        if (pixels.width == width && pixels.height == height && dpi == scale * 96) { return; }
    }

    Layer next;
    next.device_ = d3d;
    next.mipmaps_ = mipmaps;
    CD3D11_TEXTURE2D_DESC desc{DXGI_FORMAT_B8G8R8A8_UNORM, width, height, 1, mipmaps ? 0u : 1u,
        D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET};
    if (mipmaps) { desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS; }
    wil::com_ptr<ID3D11Texture2D> texture;
    THROW_IF_FAILED(d3d->CreateTexture2D(&desc, nullptr, texture.put()));
    THROW_IF_FAILED(d3d->CreateRenderTargetView(texture.get(), nullptr, next.target_.put()));
    THROW_IF_FAILED(d3d->CreateShaderResourceView(texture.get(), nullptr, next.view_.put()));
    const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
        D2D1::PixelFormat(desc.Format, D2D1_ALPHA_MODE_PREMULTIPLIED), scale * 96, scale * 96);
    wil::com_ptr<IDXGISurface2> surface;
    THROW_IF_FAILED(texture.query<IDXGIResource1>()->CreateSubresourceSurface(0, surface.put()));
    THROW_IF_FAILED(canvas_->CreateBitmapFromDxgiSurface(surface.get(), &props, next.bitmap_.put()));
    layer = std::move(next);
}

void Renderer::paint(Layer& layer, layout::Size size, float scale,
                     const std::function<void(ID2D1DeviceContext&)>& paint, bool mipmaps) {
    prepare(layer, size, scale, mipmaps);
    canvas_->SetTarget(layer.bitmap());
    const auto detach = wil::scope_exit([&] { canvas_->SetTarget(nullptr); });
    canvas_->SetDpi(96 * scale, 96 * scale);
    canvas_->SetTransform(D2D1::Matrix3x2F::Identity());
    canvas_->BeginDraw();
    auto cancel = wil::scope_exit([&] { LOG_IF_FAILED(canvas_->EndDraw()); });
    canvas_->Clear();
    paint(*canvas_.get());
    cancel.release();
    THROW_IF_FAILED(canvas_->EndDraw());
    if (mipmaps) { device_.d3d_context()->GenerateMips(layer.view_.get()); }
}

void Renderer::refract(Layer& output, const Layer& source, Lens lens) {
    THROW_HR_IF(E_INVALIDARG, &output == &source || !source.bitmap_ || source.device_ != device_.d3d_device().get());
    float dpi, unused;
    source.bitmap_->GetDpi(&dpi, &unused);
    const auto size = source.bitmap_->GetSize();
    const float scale = dpi / 96;
    prepare(output, {lens.bounds.width, lens.bounds.height}, scale, false);
    const Constants data{lens, scale, 1 / size.width, 1 / size.height};
    const auto pixels = output.bitmap_->GetPixelSize();
    const D3D11_VIEWPORT viewport{0, 0, static_cast<float>(pixels.width), static_cast<float>(pixels.height), 0, 1};

    // Record separately so the app's immediate context keeps all of its bindings.
    auto* context = commands_.get();
    context->UpdateSubresource(constants_.get(), 0, nullptr, &data, 0, 0);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertex_.get(), nullptr, 0);
    context->PSSetShader(lens_.get(), nullptr, 0);
    context->PSSetSamplers(0, 1, sampler_.addressof());
    context->PSSetConstantBuffers(0, 1, constants_.addressof());
    context->PSSetShaderResources(0, 1, source.view_.addressof());
    context->RSSetViewports(1, &viewport);
    context->OMSetRenderTargets(1, output.target_.addressof(), nullptr);
    context->Draw(3, 0);
    wil::com_ptr<ID3D11CommandList> pass;
    THROW_IF_FAILED(context->FinishCommandList(FALSE, pass.put()));
    device_.d3d_context()->ExecuteCommandList(pass.get(), TRUE);
}

} // namespace glass
