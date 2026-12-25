#include "Landscape.hpp"
#include <composia/Native.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace vista {
namespace {
using Point = D2D1_POINT_2F;
using Color = D2D1::ColorF;
using Brush = ID2D1Brush*;
constexpr float width = 1440, height = 960, shore = 542;

struct Palette {
    unsigned zenith, sky, glow, sun, snow, rock, haze, foothill, forest, shade, water;
    float sunX, sunY;
};
constexpr Palette palettes[]{{0x557cc1, 0xf4a1a0, 0xffda91, 0xfff9d2, 0xffe8cd, 0xb5758c, 0xe59489, 0x865579,
                              0x343969, 0x121f41, 0x365185, 929, 320},
                             {0x1c67ac, 0x8bd7ea, 0xffedc5, 0xfffdeb, 0xfaf9ee, 0x457aa7, 0x83bac8, 0x467f8c,
                              0x1a505c, 0x0a2a3a, 0x07949f, 522, 257},
                             {0x102456, 0x7865be, 0xff9587, 0xffefde, 0xf3c7dc, 0x665396, 0xae75aa, 0x514e8a,
                              0x262f63, 0x0c1636, 0x334584, 758, 230}};

class Print {
public:
    Print(ID2D1DeviceContext& dc, unsigned scene) : dc_(dc), p_(palettes[scene % 3]), seed_(734 + scene * 17) {
        dc_.GetFactory(factory_.put());
        THROW_IF_FAILED(dc_.CreateSolidColorBrush(Color(0), ink_.put()));
    }

    void draw(unsigned scene) {
        auto sky = gradient(0, shore, {{0, Color(p_.zenith)}, {.53f, Color(p_.sky)}, {.94f, Color(p_.glow)}});
        dc_.FillRectangle({0, 0, width, height}, sky.get());
        const Point light{p_.sunX, p_.sunY};
        auto stops = colors({{0, Color(p_.glow, .96f)}, {.44f, Color(p_.glow, .56f)}, {1, Color(p_.glow, 0)}});
        wil::com_ptr<ID2D1RadialGradientBrush> halo;
        THROW_IF_FAILED(dc_.CreateRadialGradientBrush({light, {}, 510, 373}, stops.get(), halo.put()));
        dc_.FillRectangle({0, 0, width, shore}, halo.get());
        if (scene == 2) {
            for (int i = 0; i < 245; ++i) {
                const float radius = .5f + random() * 1.3f;
                dc_.FillEllipse({{random() * width, random() * 266}, radius, radius},
                                ink(0xffffff, .28f + random() * .67f));
            }
        }
        const float sun = scene == 2 ? 46.f : 86.f;
        dc_.FillEllipse({light, sun, sun}, ink(p_.sun));
        for (int i = 0; i < 22; ++i) {
            const float x = random() * width, y = random() * 260 + 85;
            const float span = random() * 310 + 30;
            polygon({{x - span, y},
                     {x - span * .36f, y - 3},
                     {x, y - 1},
                     {x + span * .46f, y},
                     {x - span * .27f, y + 3}},
                    ink(p_.sun, .075f + .18f * random()));
        }
        for (int i = 0; i < 6; ++i) {
            const float x = 528 + i * 29.f, y = 203 + std::abs(i - 3) * 16.f + random() * 19;
            const float s = random() * 6 + 4;
            polygon({{x - s, y - 3},
                     {x - s * .36f, y - 2},
                     {x, y + .5f},
                     {x + .44f * s, y - 3},
                     {x + s, y - 5},
                     {x + .4f * s, y - .8f},
                     {x, y + 3}},
                    ink(p_.shade, .8f));
        }

        auto distant = gradient(250, shore, {{0, Color(p_.rock)}, {1, Color(p_.glow)}});
        ridge({{0, 380},
               {200, 322},
               {480, 364},
               {719, 300},
               {827, 366},
               {914, 390},
               {1067, 335},
               {1240, 322},
               {1440, 418}},
              distant.get(), 33, 0);
        auto mountain = gradient(205, shore, {{0, Color(p_.rock)}, {.72f, Color(p_.haze)}, {1, Color(p_.glow)}});
        auto edge = ridge({{0, 329},
                           {130, 276},
                           {222, 312},
                           {321, 195},
                           {387, 261},
                           {418, 243},
                           {584, 397},
                           {647, 361},
                           {780, 424},
                           {920, 450},
                           {1055, 375},
                           {1083, 396},
                           {1222, 244},
                           {1268, 270},
                           {1366, 206},
                           {1440, 247}},
                          mountain.get(), 21, 0);
        // Ragged bands of illuminated stone follow the same crest as the shaded faces.
        for (int i = 1; i <= 1437; i += 3) {
            const float t = std::clamp((380 - edge[i]) / 125, 0.f, 1.f);
            if (!t) {
                continue;
            }
            const float dx = i < p_.sunX ? 1.f : -1.f;
            const float length = (14 + 56 * random() + 28 * std::sin(i * .069f)) * t;
            const float x = static_cast<float>(i);
            if (length > 0 && (edge[i + 1] - edge[i - 1]) * dx > -.8f) {
                polygon({{x, edge[i]},
                         {x + 4, edge[i + 3]},
                         {x - dx * length * .67f, edge[i] + length},
                         {x - dx * length * .16f, edge[i] + length * .4f}},
                        ink(p_.snow, .38f * t));
            }
        }
        auto low = gradient(345, shore, {{0, Color(p_.foothill)}, {1, Color(p_.haze)}});
        ridge({{0, 317}, {220, 366}, {400, 405}, {541, 395}, {767, 487}, {910, 506}, {1245, 377}, {1440, 398}},
              low.get(), 35, 6);
        auto forest = gradient(390, shore, {{0, Color(p_.forest)}, {1, Color(p_.foothill)}});
        ridge({{0, 363}, {280, 424}, {561, 493}, {688, 526}, {815, 515}, {971, 534}, {1245, 445}, {1440, 390}},
              forest.get(), 21, 10);

        auto water = gradient(shore, height, {{0, Color(p_.glow)}, {.34f, Color(p_.sky)}, {1, Color(p_.water)}});
        dc_.FillRectangle({0, shore, width, height}, water.get());
        for (int i = 0; i < 1160; ++i) {
            float t = random(), y = shore + t * (height - shore);
            const float x = random() * width, size = 4 + random() * (100 * t + 8);
            dc_.FillRectangle({x, y, x + size, y + .5f + 1.8f * t},
                              ink(i % 3 ? p_.water : p_.sun, random() * .21f));
        }
        for (int i = 0; i < 320; ++i) {
            const float t = random(), y = shore + t * 302, size = (random() * 17 + 3) * (1 + t);
            const float x = p_.sunX + (random() + random() - 1) * (60 + t * 160);
            dc_.FillRectangle({x - size, y, x + size, y + random() * 3}, ink(p_.sun, .88f - .77f * t));
        }
        for (int side : {-1, 1}) {
            const float extent = side == -1 ? 614.f : 338.f;
            auto x = [side](float u) {
                return side == -1 ? u : width - u;
            };
            for (int i = 0; i < 112; ++i) {
                const float y = shore + i * 1.7f;
                const float t = extent * (1 - i / 122.f) + random() * 88;
                dc_.FillRectangle({std::min(x(0), x(t)), y, std::max(x(0), x(t)), y + 1.9f},
                                  ink(p_.forest, .69f - i * .005f));
            }
            polygon({{x(0), shore - 77}, {x(extent), shore}, {x(0), shore + 20}}, ink(p_.forest));
            for (int i = 0; i < 180; ++i) {
                const float u = random();
                pine(x(extent * u), shore + 6 - u * 6, (1 - u) * (66 + random() * 142) + 5, p_.forest);
            }
        }
        // A tiny sail for scale.
        const float x = scene == 1 ? 831.f : 789.f, y = 605;
        polygon({{x, y - 49}, {x - 21, y - 5}, {x, y - 6}}, ink(p_.sun));
        polygon({{x + 3, y - 39}, {x + 4, y - 6}, {x + 19, y - 5}}, ink(p_.snow));
        polygon({{x - 25, y - 3}, {x + 25, y - 3}, {x + 16, y + 3}, {x - 15, y + 3}}, ink(p_.shade));
        for (int i = 0; i < 12; ++i) {
            const float u = x + random() * 12 - i * .5f;
            dc_.FillRectangle({u - 7, y + 6 + i * 2.f, u + 9, y + 7 + i * 2.f}, ink(p_.sun, .42f));
        }

        for (int side : {-1, 1}) {
            for (int i = 0; i < 84; ++i) {
                const float u = random();
                const float h = (1 - u) * (random() * 376 + 264) + 48;
                pine(side == -1 ? 388 * u : width - 445 * u, height + 25, h, p_.shade);
            }
        }
        auto shade = gradient(540, height,
                              {{0, Color(p_.shade, 0)}, {.65f, Color(p_.shade, .65f)}, {1, Color(p_.shade, .91f)}});
        dc_.FillRectangle({0, 540, width, height}, shade.get());
    }

private:
    float random() {
        seed_ = seed_ * 1664525u + 1013904223u;
        return static_cast<float>(seed_ >> 8) / 16777216.f;
    }
    Brush ink(unsigned color, float alpha = 1) {
        ink_->SetColor(Color(color, alpha));
        return ink_.get();
    }
    wil::com_ptr<ID2D1GradientStopCollection> colors(std::initializer_list<D2D1_GRADIENT_STOP> stops) {
        wil::com_ptr<ID2D1GradientStopCollection> result;
        THROW_IF_FAILED(
            dc_.CreateGradientStopCollection(stops.begin(), static_cast<UINT>(stops.size()), result.put()));
        return result;
    }
    wil::com_ptr<ID2D1LinearGradientBrush> gradient(float y1, float y2,
                                                    std::initializer_list<D2D1_GRADIENT_STOP> stops) {
        wil::com_ptr<ID2D1LinearGradientBrush> brush;
        THROW_IF_FAILED(dc_.CreateLinearGradientBrush({{0, y1}, {0, y2}}, colors(stops).get(), brush.put()));
        return brush;
    }
    void polygon(std::span<const Point> pts, Brush brush) {
        wil::com_ptr<ID2D1PathGeometry> shape;
        THROW_IF_FAILED(factory_->CreatePathGeometry(shape.put()));
        wil::com_ptr<ID2D1GeometrySink> sink;
        THROW_IF_FAILED(shape->Open(sink.put()));
        sink->BeginFigure(pts.front(), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLines(pts.data() + 1, static_cast<UINT>(pts.size() - 1));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
        THROW_IF_FAILED(sink->Close());
        dc_.FillGeometry(shape.get(), brush);
    }
    void polygon(std::initializer_list<Point> pts, Brush brush) {
        polygon(std::span{pts.begin(), pts.size()}, brush);
    }
    void pine(float x, float y, float h, unsigned color) {
        std::vector<Point> pts;
        pts.reserve(84);
        for (int side : {-1, 1}) {
            for (int i = 0; i <= 20; ++i) {
                const float t = (side == -1 ? i : 20 - i) / 20.f;
                const float w = h * t * (.072f + random() * .09f);
                pts.push_back({x + side * w, y - h * (1 - t)});
                pts.push_back({x + side * w * .47f, y - h * (1 - t + .04f)});
            }
        }
        polygon(pts, ink(color));
    }
    std::array<float, 1441> ridge(std::initializer_list<Point> peaks, Brush brush, float rough, float trees) {
        std::array<float, 1441> edge{};
        std::vector<Point> line{{0, shore}};
        auto peak = peaks.begin();
        float a = 0, b = 0;
        for (int i = 0; i <= 1440; ++i) {
            const auto x = static_cast<float>(i);
            if (x > peak[1].x) {
                ++peak;
            }
            a = a * .98f + (random() - .5f) * rough * .15f;
            b = b * .74f + (random() - .5f) * rough * .11f;
            edge[i] =
                std::lerp(peak->y, peak[1].y, (x - peak->x) / (peak[1].x - peak->x)) + a + b - trees * random();
            line.push_back({x, edge[i]});
        }
        line.push_back({width, shore});
        polygon(line, brush);
        return edge;
    }

    ID2D1DeviceContext& dc_;
    Palette p_;
    std::uint32_t seed_;
    wil::com_ptr<ID2D1Factory> factory_;
    wil::com_ptr<ID2D1SolidColorBrush> ink_;
};
}

void landscape(ID2D1DeviceContext& canvas, unsigned scene) {
    Print{canvas, scene}.draw(scene);
}
} // namespace vista
