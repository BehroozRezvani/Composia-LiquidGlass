#include "Glass.hpp"
#include <composia/Application.hpp>
#include <iostream>

using namespace composia;
using namespace glass;

namespace {
void check(bool success, const char* reason) {
    if (!success) { throw std::runtime_error(reason); }
}

struct Pixel { BYTE b, g, r, a; };
Pixel pixel(GraphicsDevice& graphics, const Layer& layer, UINT x, UINT y) {
    wil::com_ptr<ID2D1Bitmap1> copy;
    const auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        layer.bitmap()->GetPixelFormat());
    THROW_IF_FAILED(graphics.d2d_context()->CreateBitmap({1, 1}, nullptr, 0, properties, copy.put()));
    const D2D1_RECT_U rect{x, y, x+1, y+1};
    THROW_IF_FAILED(copy->CopyFromBitmap(nullptr, layer.bitmap(), &rect));
    D2D1_MAPPED_RECT data;
    THROW_IF_FAILED(copy->Map(D2D1_MAP_OPTIONS_READ, &data));
    const auto value = *reinterpret_cast<const Pixel*>(data.bits);
    THROW_IF_FAILED(copy->Unmap());
    return value;
}

void optics(GraphicsDevice& graphics) {
    Renderer glass{graphics};
    Layer image, lens;
    bool recreated = false;
    for (float scale : {1.f, 1.f, 1.5f, 2.f}) {
        glass.paint(image, {200, 96}, scale, [](ID2D1DeviceContext& dc) {
            dc.Clear(D2D1::ColorF(0x050505));
            wil::com_ptr<ID2D1SolidColorBrush> ink;
            THROW_IF_FAILED(dc.CreateSolidColorBrush(D2D1::ColorF(0xe00000), ink.put()));
            dc.FillRectangle({46, 0, 59, 96}, ink.get());
        });
        const auto sample = [&](int x, int y) {
            return pixel(graphics, lens, static_cast<UINT>(x * scale), static_cast<UINT>(y * scale));
        };
        Lens spec{{30, 8, 140, 80}, 34};
        glass.refract(lens, image, spec);
        check(sample(0, 0).a == 0, "Corner must remain transparent");
        check(sample(70, 40).a == 255, "Interior must cover the scene");
        const auto bent = sample(10, 40);
        spec.depth = 0;
        auto* before = lens.bitmap();
        glass.refract(lens, image, spec);
        const auto flat = sample(10, 40);
        check(lens.bitmap() == before, "Reallocated a matching tile");
        check(bent.r > flat.r + 65 && bent.r > bent.g + 60, "Lens did not bend the red stripe");
        spec.lightX = 1;
        spec.lightY = 0;
        glass.refract(lens, image, spec);
        check(sample(10, 40).g > flat.g + 8, "Highlight did not follow the light");
        spec.widening = 3;
        glass.refract(lens, image, spec);
        check(lens.bitmap() == before && sample(4,40).a == 255, "Deformation resized the tile or lost its edge");
        spec.widening = 0;
        spec.tint = -.62f;
        glass.paint(image, {200,96}, scale, [](auto& dc) { dc.Clear(D2D1::ColorF(0xffffff)); });
        glass.refract(lens, image, spec);
        check(sample(70,40).r < 135, "Toolbar lost contrast over a white background");
        if (!recreated) {
            graphics.recreate();
            recreated = true;
            bool rejected = false;
            try { glass.refract(lens, image, spec); }
            catch (const wil::ResultException& error) { rejected = error.GetErrorCode() == E_INVALIDARG; }
            check(rejected, "Accepted a stale backdrop");
        }
    }
}
}

int main(int argc, char** argv) try {
    Application app{argc == 2 && std::string_view(argv[1]) == "--warp"};
    optics(app.graphics());
    app.close();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
