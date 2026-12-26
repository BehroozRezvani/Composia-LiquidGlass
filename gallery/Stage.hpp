#pragma once

#include "Glass.hpp"
#include <composia/Application.hpp>
#include <composia/Controls.hpp>
#include <composia/ElementWindow.hpp>
#include <composia/Panel.hpp>
#include <composia/ScopedSurfaceDraw.hpp>
#include <array>
#include <chrono>

namespace vista {
using namespace composia;
namespace ui = composia::controls;
using layout::Point;
using layout::Rect;
using layout::Size;
using Clock = std::chrono::steady_clock;

// The exact damped oscillator solution between paints. Changing the destination
// retains both the current position and velocity.
struct Spring {
    float value{}, target{}, velocity{};
    Clock::time_point last{};
    bool to(float goal, Clock::time_point now, bool animate, float omega = 16, float damping = .6f);
    bool step(Clock::time_point now, bool animate, float omega = 16, float damping = .6f);
    bool advance(float seconds, float omega, float damping);
};

struct Swell {
    Spring width, height, press;
    Point contact{};
    bool update(bool hover, bool down, Clock::time_point, bool animate, Point at = {});
    Point expansion(Size face) const;
};

struct Knob {
    static constexpr float inset = 22;
    static constexpr float sliderUnit = .154f;
    Spring travel, press;
    float strain{};
    bool update(float value, bool held, bool toggle, float span, Clock::time_point, bool animate,
                bool dragging = false);
    glass::Lens lens(float x, float y, bool toggle) const;
};

struct Track {
    glass::Layer base, thumb;
    Knob knob;
    glass::Lens shape{};
    std::uint64_t revision{};
    float position{};
};

// A reversible visual transition. Composia owns the live list and its selection.
struct MenuMotion {
    Clock::time_point last{};
    float time{}, open{}, bridge{}, visibility{};
    bool opening{};
    bool update(bool expanded, Clock::time_point, bool animate);
    float pull() const;
    float opacity(std::size_t row) const;
    glass::Join shape(Rect anchor, Rect panel) const;
};

struct Tile {
    glass::Layer layer;
    glass::Lens shape{};
    std::uint64_t serial{}, revision{};
};

class Stage final : public Element {
public:
    using TimeSource = std::function<Clock::time_point()>;
    explicit Stage(Application&, bool opaque, TimeSource = Clock::now);
    void settings();
    void point(Point);
    void navigate(float pages);
    void reset();
    float destination() const { return scroll_.target; }
    void cycleMaterial();
    glass::Material material() const { return material_; }
    bool moving() const { return timer_.running(); }
    bool still{}; // Also used for deterministic offscreen rendering.
    std::shared_ptr<ui::Dropdown> filter;
    std::shared_ptr<ui::Toggle> night;
    std::shared_ptr<ui::Slider> brightness;
    std::shared_ptr<ui::Button> previous, next, resetButton;

private:
    void on_layout_updated() override;
    bool on_pointer(const PointerEvent&) override;
    bool on_key(const KeyEvent&) override;
    void paint(ScopedSurfaceDraw&) override;
    void backdrop(Size, float scale);
    void request(Rect);
    Point contact(Rect, ui::State) const;
    static Rect buttonBounds(Rect);
    void updateButton(ScopedSurfaceDraw&, const ui::Control&, Swell&, bool active);
    void plate(ScopedSurfaceDraw&, Tile&, Rect, float radius, float tint, const Swell* = nullptr);
    void updateMenu(ScopedSurfaceDraw&);
    void drawRow(ScopedSurfaceDraw&, std::size_t, std::wstring_view, Size, ui::State);
    void closingRows(ScopedSurfaceDraw&);
    void menuSlice(ScopedSurfaceDraw&, Rect);
    Point light(Rect) const;
    void illuminate(glass::Lens&, Rect) const;
    void renderTile(Tile&, const glass::Lens&);
    void focus(ScopedSurfaceDraw&, Size, ui::State);
    std::shared_ptr<ui::Button> button(std::wstring, std::function<void()>, wchar_t icon);
    void makeFilter();
    void arrangeFilter();
    void picture(ID2D1DeviceContext&, ID2D1Bitmap1*, float w, float h, float top);
    void traffic(unsigned, std::wstring, unsigned command);
    void track(ScopedSurfaceDraw&, const ui::Control&, ui::State, Track&, float position);
    void toolbar(ScopedSurfaceDraw&, Size);

    Application& app_;
    TimeSource clock_;
    glass::Renderer glass_;
    glass::Layer scene_;
    std::array<glass::Layer, 3> prints_;
    std::uint64_t generation_{}, serial_{};
    bool dirty_{true}, opaque_{}, solid_{}, animate_{};
    float scale_{};
    Point origin_{}, pointer_{-500, -500};
    Size view_{};
    Clock::time_point now_{};
    Spring scroll_;
    glass::Material material_{glass::Material::hybrid};
    Tile bar_, trigger_, menu_, transition_, resetTile_;
    Swell filterSwell_, resetSwell_;
    MenuMotion motion_;
    Rect panel_{}, list_{};
    struct Row { Rect rect; ui::State state; };
    std::array<Row, 4> rows_{};
    bool joining_{};
    Connection filterChanged_;
    Track nightTrack_, exposure_;
    Spring dusk_;
    Connection nightChanged_;
    Connection brightnessChanged_;
    std::shared_ptr<Panel> dock_;
    Rect damage_{};
    Timer timer_;
    Connection changed_;
};

class Viewer final : public ElementWindow {
public:
    Viewer(Application&, const std::shared_ptr<Stage>&);

private:
    std::optional<LRESULT> on_message(UINT, WPARAM, LPARAM) override;
    std::shared_ptr<Stage> stage_;
    Connection shortcuts_;
};
} // namespace vista
