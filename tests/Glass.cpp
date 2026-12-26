#include "Glass.hpp"
#include <composia/Application.hpp>
#include <composia/ScopedSurfaceDraw.hpp>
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

void capture(GraphicsDevice& graphics) {
    using namespace winrt::Windows::Graphics::DirectX;
    Renderer renderer;
    Layer source, output;
    for (UINT dpi : {96u, 144u}) {
        auto surface = graphics.composition_device().CreateDrawingSurface({240, 160},
            DirectXPixelFormat::B8G8R8A8UIntNormalized, DirectXAlphaMode::Premultiplied);
        {
            ScopedSurfaceDraw first{surface, graphics, dpi};
            first.clear_opaque(0x191919);
            first.finish();
        }
        ScopedSurfaceDraw draw{surface, graphics, dpi, RECT{32, 20, 152, 110}};
        draw.clear_opaque(0x1055dc);
        auto* dc = draw.context().get();
        // Leave both the surface clip and the control clip in place.
        dc->PushAxisAlignedClip({30, 28, 66, 60}, D2D1_ANTIALIAS_MODE_ALIASED);
        auto pop = wil::scope_exit([&] { dc->PopAxisAlignedClip(); });
        const auto [x, y] = draw.update_offset();
        check(renderer.capture(source, *dc, {UINT(x), UINT(y), UINT(x + 120), UINT(y + 90)}),
              "Could not sample a clipped composition surface");
        Lens spec{{0, 0, 72, 56}, 20};
        spec.blur = 20; // Force a mip above level zero.
        renderer.refract(output, source, spec);
        dc->DrawBitmap(output.bitmap(), {26, 24, 98, 80});
        pop.release();
        dc->PopAxisAlignedClip();
        draw.finish();
        const auto color = pixel(graphics, source, 5, 5);
        check(color.r == 0x10 && color.g == 0x55 && color.b == 0xdc, "Sample used a stale atlas origin");
        check(pixel(graphics, output, 36, 28).b > 140, "Sample failed to reach the shader");
        graphics.recreate();
    }
}

void materials(GraphicsDevice& graphics) {
    Renderer glass{graphics};
    Layer image, output;
    Lens spec{{0, 0, 512, 80}, 34};
    for (float scale : {1.f, 1.5f, 2.f}) {
        glass.paint(image, {512, 80}, scale, [](auto& dc) {
            dc.Clear(D2D1::ColorF(0x000000u));
            wil::com_ptr<ID2D1SolidColorBrush> ink;
            THROW_IF_FAILED(dc.CreateSolidColorBrush(D2D1::ColorF(0xffffff), ink.put()));
            dc.FillRectangle({128, 0, 256, 80}, ink.get());
            for (float x = 256; x < 512; x += 16) {
                dc.FillRectangle({x, 0, x + 8, 80}, ink.get());
            }
        });
        const auto red = [&](UINT x) {
            return int(pixel(graphics, output, UINT(x * scale), UINT(40 * scale)).r);
        };
        for (auto material : {Material::hybrid, Material::frosted, Material::clear, Material::liquid}) {
            spec.material = material;
            spec.tint = material == Material::liquid || material == Material::clear ? 0 : -.64f;
            glass.refract(output, image, spec);
            const int fine = red(388) - red(396);
            const int broad = red(192) - red(64);
            std::cout << "scale " << scale << ", material " << int(material) << ", broad " << broad
                      << ", fine " << fine << '\n';
            if (material == Material::clear || material == Material::liquid) {
                check(fine > 190 && broad > 190, "Lost sharp contrast in transparent glass");
                if (material == Material::liquid) {
                    const auto bottom = pixel(graphics, output, UINT(64 * scale), UINT(70 * scale));
                    const auto shadow = pixel(graphics, output, UINT(64 * scale), UINT(75 * scale));
                    check(bottom.r < 5, "Caustic spread too far into the face");
                    check(shadow.a > 0 && shadow.a < 12, "Liquid shadow lost its soft falloff");
                    for (float tint : {-.6f, .6f}) {
                        spec.tint = tint;
                        glass.refract(output, image, spec);
                        const int base = tint < 0 ? 0 : 153;
                        check(std::abs(red(64) - base) <= 1 && std::abs(red(192) - base - 92) <= 2,
                              "Liquid must tint the lit scene at constant coverage");
                        check(std::abs(red(388) - red(396) - 92) <= 2, "Liquid blurred the center");
                    }
                }
                if (material == Material::clear) {
                    spec.tint = -.64f;
                    glass.refract(output, image, spec);
                    check(red(192) < 110, "White icons lost contrast on clear glass");
                    spec.tint = .32f;
                    glass.refract(output, image, spec);
                    check(red(64) >= 135, "Dark labels lost contrast on clear glass");
                }
            } else {
                check(std::abs(fine) < 10 && broad > 60, "Frost lost broad shapes or aliased fine stripes");
                if (material == Material::hybrid) {
                    check(red(192) < 110, "Hybrid toolbar lost white icon contrast");
                    const auto upper = pixel(graphics, output, UINT(192 * scale), UINT(32 * scale));
                    const auto lower = pixel(graphics, output, UINT(192 * scale), UINT(55 * scale));
                    check(upper.r >= 89 && upper.r <= 94 && lower.r >= upper.r + 5,
                          "Dark hybrid lost the reflection across the top of the lens");
                }
                spec.tint = .38f;
                glass.refract(output, image, spec);
                check(red(64) >= 126 && red(192) >= 250, "Light tone curve lost its range");
            }
        }
    }
}

void panelBend(GraphicsDevice& graphics) {
    Renderer glass{graphics};
    Layer image, output;
    for (float scale : {1.f, 2.f}) {
        glass.paint(image, {240, 320}, scale, [](auto& dc) {
            dc.Clear(D2D1::ColorF(0x000000u));
            wil::com_ptr<ID2D1SolidColorBrush> ink;
            THROW_IF_FAILED(dc.CreateSolidColorBrush(D2D1::ColorF(0xff0000), ink.put()));
            dc.FillRectangle({18, 18, 222, 30}, ink.get());
        });
        Lens spec{{0, 0, 240, 320}, 18};
        spec.reflection = 0;
        spec.lightMix = 0;
        glass.refract(output, image, spec);
        const auto rim = pixel(graphics, output, UINT(120 * scale), UINT(7 * scale));
        check(rim.r > 140 && rim.g < 40, "Panel refracted past the stripe near its edge");
    }
}

void pressedShadow(GraphicsDevice& graphics) {
    Renderer glass{graphics};
    Layer image, output;
    for (float scale : {1.f, 1.25f, 1.75f, 2.f}) {
        glass.paint(image, {182, 84}, scale, [](auto& dc) { dc.Clear(D2D1::ColorF(0x505050)); });
        Lens spec{{0, 0, 182, 84}, 30, 12.24f};
        spec.pressure = 1;
        spec.widening = 3.92f;
        glass.refract(output, image, spec);
        const auto size = output.bitmap()->GetPixelSize();
        check(pixel(graphics, output, 0, UINT(54 * scale)).a == 0 &&
              pixel(graphics, output, size.width - 1, UINT(54 * scale)).a == 0,
              "Button shadow cut off at a vertical edge");
        check(pixel(graphics, output, UINT(91 * scale), UINT(77 * scale)).a > 5,
              "Pressed button lost its shadow");
    }
}

void thumb(GraphicsDevice& graphics) {
    Renderer glass{graphics};
    Layer image, output;
    glass.paint(image, {44, 40}, 1, [](auto& dc) { dc.Clear(D2D1::ColorF(0x102040)); });
    Lens spec{{0, 0, 44, 40}, 10, 10};
    spec.material = Material::thumb;
    glass.refract(output, image, spec);
    auto* tile = output.bitmap();
    check(pixel(graphics, output, 22, 20).r == 255, "Resting thumb is not white");
    spec.pressure = 1;
    spec.widening = 8;
    glass.refract(output, image, spec);
    const auto center = pixel(graphics, output, 22, 20);
    check(tile == output.bitmap() && center.b > center.r + 30, "Pressed thumb lost the track");
}

void bridge(GraphicsDevice& graphics) {
    Renderer glass{graphics};
    Layer image, output;
    for (float scale : {1.f, 2.f}) {
        glass.paint(image, {180, 180}, scale, [](auto& dc) {
            dc.Clear(D2D1::ColorF(0x102040));
            wil::com_ptr<ID2D1SolidColorBrush> ink;
            THROW_IF_FAILED(dc.CreateSolidColorBrush(D2D1::ColorF(0xc05924), ink.put()));
            dc.FillRectangle({0, 74, 180, 82}, ink.get());
        });
        Lens spec{{0, 0, 180, 180}, 24};
        spec.material = Material::hybrid;
        spec.join = {{20, 6, 140, 48}, {6, 66, 168, 108}, 18, 32, 34, .45f};
        glass.refract(output, image, spec);
        const auto alpha = [&](int x, int y) {
            return pixel(graphics, output, UINT(x * scale), UINT(y * scale)).a;
        };
        check(alpha(90, 60) == 255 && alpha(32, 60) < 50, "Missing or full-width menu bridge");
        auto* tile = output.bitmap();
        spec.join.softness = 0;
        glass.refract(output, image, spec);
        check(output.bitmap() == tile && alpha(90, 60) < 50, "Menu did not detach in place");
        check(alpha(90, 32) == 255 && alpha(90, 100) == 255, "Detached surface disappeared");

        // When the neck has disappeared, the panel must match its own tile
        // even if the trigger still has a different tint, light and pressure.
        spec.tint = .38f;
        spec.pressure = 1;
        spec.lightX = -1;
        spec.lightY = 0;
        spec.join.lightY = -1;
        Layer separate;
        Lens panel{{0, 60, 180, 120}, 18};
        panel.tint = .45f;
        panel.lightX = 0;
        panel.lightY = -1;
        for (auto kind : {Material::hybrid, Material::frosted, Material::clear, Material::liquid}) {
            spec.material = panel.material = kind;
            glass.refract(output, image, spec);
            glass.refract(separate, image, panel);
            for (UINT y : {7u, 10u, 60u}) {
                const auto a = pixel(graphics, output, UINT(90 * scale), UINT((y + 60) * scale));
                const auto b = pixel(graphics, separate, UINT(90 * scale), UINT(y * scale));
                check(std::abs(a.r - b.r) <= 1 && std::abs(a.g - b.g) <= 1 && std::abs(a.b - b.b) <= 1,
                      "Menu lighting changed at handoff");
            }
        }
    }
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
            // Center the stripe on the refracted ray, well clear of the flat sample.
            dc.FillRectangle({48, 0, 61, 96}, ink.get());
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
        // The liquid highlight is a thin line just inside the left rim.
        // On this small lens the line is about two device pixels from the boundary.
        const auto rim = [&] { return pixel(graphics, lens, UINT(6 * scale) + 2, UINT(40 * scale)); };
        const auto beforeLight = rim();
        spec.lightX = -1;
        spec.lightY = 0;
        glass.refract(lens, image, spec);
        check(rim().g > beforeLight.g + 8, "Highlight did not follow the light");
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
    capture(app.graphics());
    optics(app.graphics());
    materials(app.graphics());
    panelBend(app.graphics());
    pressedShadow(app.graphics());
    thumb(app.graphics());
    bridge(app.graphics());
    app.close();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
