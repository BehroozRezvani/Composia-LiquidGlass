#include "../src/Backdrop.hpp"
#include "../src/Drawing.hpp"
#include <composia/LiquidGlass.hpp>
#include "../src/Motion.hpp"
#include "../src/Rows.hpp"
#include <composia/Application.hpp>
#include <composia/TextLayout.hpp>
#include <composia/ScopedSurfaceDraw.hpp>
#include <composia/TextBox.hpp>
#include <composia/Panel.hpp>
#include <composia/Picker.hpp>
#include <composia/Progress.hpp>
#include <composia/ElementWindow.hpp>
#include <composia/Text.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <string_view>

using namespace composia;
namespace ui = composia::controls;
using liquidglass::Theme;

namespace {
void require(bool condition, const char* message) {
    if (!condition) { throw std::runtime_error(message); }
}

// Read a DIP position from the actual Composition atlas, including its BeginDraw offset.
std::uint32_t pixel(Application& app, ElementTree& tree, float x, float y, UINT dpi = 96, UINT width = 1, UINT height = 1) {
    using namespace winrt::Windows::Graphics::DirectX;
    const auto& graphics = app.graphics();
    auto surface = graphics.composition_device().CreateDrawingSurface({512, 512},
        DirectXPixelFormat::B8G8R8A8UIntNormalized, DirectXAlphaMode::Premultiplied);
    tree.update_layout();
    ScopedSurfaceDraw draw{surface, graphics, dpi};
    tree.paint(draw);
    auto* dc = draw.context().get();
    wil::com_ptr<ID2D1Bitmap1> copy;
    const auto properties = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        dc->GetPixelFormat());
    THROW_IF_FAILED(dc->CreateBitmap({width, height}, nullptr, 0, properties, copy.put()));
    const auto offset = draw.update_offset();
    const UINT32 left = offset.x + static_cast<UINT32>(x * dpi / 96);
    const UINT32 top = offset.y + static_cast<UINT32>(y * dpi / 96);
    const D2D1_RECT_U source{left, top, left + width, top + height};
    // CopyFromRenderTarget requires an empty clip stack. Restore the surface clip before finish.
    dc->PopAxisAlignedClip();
    const HRESULT copied = copy->CopyFromRenderTarget(nullptr, dc, &source);
    dc->PushAxisAlignedClip(draw.update_bounds(), D2D1_ANTIALIAS_MODE_ALIASED);
    THROW_IF_FAILED(copied);
    draw.finish();
    D2D1_MAPPED_RECT data;
    THROW_IF_FAILED(copy->Map(D2D1_MAP_OPTIONS_READ, &data));
    // Larger patches let tests find ink without depending on a particular glyph rasterizer.
    std::uint32_t color{};
    for (UINT row = 0; row < height; ++row) {
        for (UINT col = 0; col < width; ++col) {
            auto* b = data.bits + row * data.pitch + 4 * col;
            color = std::max(color, std::uint32_t((b[2] << 16) | (b[1] << 8) | b[0]));
        }
    }
    THROW_IF_FAILED(copy->Unmap());
    return color;
}

void motion() {
    using namespace liquidglass::detail;
    using namespace std::chrono_literals;
    require(!Theme{Appearance{.animations = false}}.animations(), "Ignored the system motion preference");
    Transition t;
    Frame first{Time{}, true};
    require(t.to(first, 0) == 0 && !first.moving, "An initial state started an animation");
    require(t.to(first, 1) == 0 && first.moving, "The first frame skipped the starting state");
    Frame mid{first.now + 40ms, true};
    const auto value = t.to(mid, 1);
    require(value > 0 && value < 1 && t.to(mid, 0) == value, "Reversing changed the displayed value");
    Frame end{mid.now + 150ms, true};
    require(t.to(end, 0) == 0 && !end.moving, "The transition did not finish");
    t.to(end, 1);
    Frame reduced{end.now + 5ms, false};
    require(t.to(reduced, 1) == 1 && !reduced.moving, "Disabling animations left a transition running");
}

// Pump the desktop dispatcher until a renderer damages the tree. A missing tick
// fails on the deadline, independent of the machine's frame rate.
void next_frame(ElementTree& tree) {
    const auto deadline = GetTickCount64() + 3000;
    while (!tree.take_dirty_bounds()) {
        require(GetTickCount64() < deadline, "An animation did not request another frame");
        MsgWaitForMultipleObjectsEx(0, nullptr, 30, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
}

void motion_lifetime() {
    using liquidglass::detail::Motion;
    auto target = std::make_shared<Element>();
    ElementTree tree(target);
    tree.set_viewport({50, 50});
    (void)tree.take_dirty_bounds();
    bool stale{};
    for (int i = 0; i < 100; ++i) {
        Motion abandoned{true};
        abandoned.request([&] { stale = true; }, 1);
    }
    Motion reduced{false};
    reduced.request([&] { stale = true; }, 1);
    Motion live{true};
    int paints{};
    live.request([&] { stale = true; }, 500);
    live.request([&] { ++paints; target->invalidate(); });
    next_frame(tree);
    require(!stale && paints == 1, "A cancelled or superseded repaint ran");
}


void tiles(Application& app) {
    using namespace winrt::Windows::Graphics::DirectX;
    liquidglass::detail::Backdrop backdrop{liquidglass::Material::hybrid, false};
    std::array<liquidglass::detail::Backdrop::Tile, 6> tiles;
    std::array<wil::com_ptr<ID2D1Bitmap1>, 6> originals;
    auto& graphics = app.graphics();
    auto surface = graphics.composition_device().CreateDrawingSurface({560, 360},
        DirectXPixelFormat::B8G8R8A8UIntNormalized, DirectXAlphaMode::Premultiplied);
    for (int pass = 0; pass < 2; ++pass) {
        ScopedSurfaceDraw draw{surface, graphics, 120};
        draw.clear_opaque(pass ? 0x003399 : 0x554433);
        for (unsigned i = 0; i < tiles.size(); ++i) {
            // Move through the capture margin to the opposite edge on the next paint.
            const float width = 110 + 22.f * i;
            const layout::Rect r{pass ? 448 - width : 105, 8 + i * 46.f, width, 44};
            require(backdrop.draw(tiles[i], draw, {r, 16, 4}), "Glass unavailable on a drawing surface");
            if (pass) {
                require(originals[i].get() == backdrop.cached_source(), "Six controls thrashed the texture cache");
            } else {
                originals[i] = backdrop.cached_source();
            }
        }
        draw.finish();
    }
}

void transparent_labels(Application& app) {
    const Theme theme{Appearance{.highContrast = true, .colors = {.window = 0x111111, .windowText = 0xffffff,
        .buttonFace = 0xffffff, .buttonText = 0, .highlight = 0x003399, .highlightText = 0xffffff, .grayText = 0x777777}}};
    auto button = std::make_shared<ui::Button>(L"Apply", [] {});
    theme.apply(*button, liquidglass::ButtonStyle::plain);
    ElementTree actions(button);
    actions.set_background(theme.colors().window);
    actions.set_viewport({160, 48});
    require(pixel(app, actions, 40, 8, 96, 80, 32) > 0xaaaaaa, "Plain label lost against the window");
    actions.pointer({PointerEvent::Kind::move, {50, 24}});
    require(pixel(app, actions, 15, 24) == theme.tokens().accent &&
            pixel(app, actions, 40, 8, 96, 80, 32) > 0xaaaaaa, "Hot plain button lost its highlight");

    auto toggle = std::make_shared<ui::Toggle>(L"Night");
    theme.apply(*toggle, liquidglass::ToggleStyle::toggleSwitch);
    ElementTree switches(toggle);
    switches.set_background(theme.colors().window);
    switches.set_viewport({160, 48});
    require(pixel(app, switches, 68, 8, 96, 88, 32) > 0xaaaaaa, "Switch label lost against the window");
    toggle->set_enabled(false);
    const auto dimmed = pixel(app, switches, 68, 8, 96, 88, 32);
    require(dimmed > theme.colors().window && dimmed <= theme.tokens().disabled, "Switch lost its disabled text");
}

void slider_rim(Application& app) {
    const Theme theme{Appearance{.animations = false}};
    glass::Lens lens{{0, 0, 44, 40}, 5, 15};
    lens.widening = 3;
    auto thumb = std::make_shared<Panel>([&](ScopedSurfaceDraw& draw, layout::Size) {
        liquidglass::detail::slider_surface({draw, theme.tokens(), {}, theme.colors(), false}, lens);
    });
    ElementTree tree(thumb);
    tree.set_viewport({44, 40});
    tree.set_background(0xffffff);
    const auto flat = pixel(app, tree, 22, 15);
    lens.radius = 7;
    lens.inset = 13;
    lens.pressure = .5f;
    const auto moving = pixel(app, tree, 22, 13);
    require(flat < moving && moving < 0xffffff && pixel(app, tree, 22, 15) == 0xffffff,
            "The slider edge did not follow the growing lens");
    lens.pressure = 1;
    require(pixel(app, tree, 22, 13) == 0xffffff, "The slider edge covered the fully pressed lens");
}

void disabled_button(Application& app) {
    auto button = std::make_shared<ui::Button>(L"Save", [] {});
    button->set_enabled(false);
    Theme{Appearance{.animations = false}, liquidglass::Material::opaque}.apply(*button);
    ElementTree tree(button);
    tree.set_viewport({160, 48});
    tree.set_background(0x203040);
    const auto edge = pixel(app, tree, 4, 24);
    tree.pointer({PointerEvent::Kind::move, {80, 24}});
    require(pixel(app, tree, 4, 24) == edge, "A disabled button expanded under the pointer");
}

void switch_contrast(Application& app) {
    const Appearance hc{.highContrast = true, .colors = {.buttonFace = 0x202020, .buttonText = 0xffffff,
        .highlight = 0x006080, .highlightText = 0xffff00, .grayText = 0x707070}};
    auto toggle = std::make_shared<ui::Toggle>(L"Night");
    Theme{hc}.apply(*toggle, liquidglass::ToggleStyle::switchOnly);
    ElementTree tree(toggle);
    tree.set_viewport({66, 44});
    tree.pointer({PointerEvent::Kind::down, {22, 22}, PointerEvent::Button::left});
    tree.pointer({PointerEvent::Kind::move, {44, 22}, PointerEvent::Button::left});
    require(!toggle->checked() && pixel(app, tree, 20, 22) == hc.colors.highlight &&
            pixel(app, tree, 44, 22) == hc.colors.highlightText, "The switch colors lagged behind the drag");
    tree.key({VK_ESCAPE, true});
    tree.pointer({PointerEvent::Kind::up, {44, 22}, PointerEvent::Button::left});
    require(!toggle->checked() && pixel(app, tree, 44, 22) == hc.colors.buttonFace,
            "Cancelling the drag left the track highlighted");
    toggle->set_enabled(false);
    require(pixel(app, tree, 22, 13) == hc.colors.grayText, "Disabled switch kept a bright outline");
    toggle->set_enabled(true);
    const Theme opaque{Appearance{}, liquidglass::Material::opaque};
    opaque.apply(*toggle, liquidglass::ToggleStyle::switchOnly);
    require(pixel(app, tree, 40, 12) == opaque.tokens().border, "Opaque switch lost its track edge");
}

void slider_contrast(Application& app) {
    const Appearance hc{.highContrast = true, .colors = {.window = 0x131326, .windowText = 0xffffff,
        .buttonFace = 0x282828, .buttonText = 0xbbbbbb, .highlight = 0xffee32, .grayText = 0x707070}};
    auto slider = std::make_shared<ui::Slider>(L"Level", 0, 100, 50);
    Theme{hc}.apply(*slider);
    ElementTree tree(slider);
    tree.set_viewport({180, 44});
    require(pixel(app, tree, 140, 22) == hc.colors.window && pixel(app, tree, 140, 19) == hc.colors.windowText,
            "Contrast slider needs a hollow unfilled track");
    tree.pointer({PointerEvent::Kind::down, {90, 22}, PointerEvent::Button::left});
    require(pixel(app, tree, 15, 22) == hc.colors.highlight, "Pressing the thumb shortened the slider track");
    tree.pointer({PointerEvent::Kind::up, {90, 22}, PointerEvent::Button::left});
    for (float end : {0.f, 179.f}) {
        tree.pointer({PointerEvent::Kind::down, {end, 22}, PointerEvent::Button::left});
        require(pixel(app, tree, end == 0 ? 6 : 173, 22) == hc.colors.buttonFace,
                "Pressing a fixed-size thumb moved it away from the end stop");
        tree.pointer({PointerEvent::Kind::up, {end, 22}, PointerEvent::Button::left});
    }
    slider->set_value(50);
    slider->set_enabled(false);
    require(pixel(app, tree, 140, 19) == hc.colors.grayText, "Disabled slider retained a bright track");
}

void variants(Application& app) {
    const Theme look{Appearance{.animations = false}};
    auto button = std::make_shared<ui::Button>(L"", [] {});
    ElementTree actions(button);
    actions.set_viewport({160, 48});
    actions.set_background(0x203040);
    look.apply(*button, liquidglass::ButtonStyle::plain);
    require(pixel(app, actions, 24, 24) == 0x203040, "Plain button covered the backdrop");
    look.apply(*button, liquidglass::ButtonStyle::accent);
    require(pixel(app, actions, 24, 24) != 0x203040, "Missing accent button");

    auto toggle = std::make_shared<ui::Toggle>(L"Night");
    look.apply(*toggle, liquidglass::ToggleStyle::switchOnly);
    ElementTree tree(toggle);
    tree.set_viewport({66, 50});
    tree.set_background(0x222222);
    const auto before = pixel(app, tree, 22, 25);
    toggle->set_checked(true);
    require(pixel(app, tree, 22, 25) != before, "Switch did not move to its new position");
    for (auto axis : {layout::Axis::vertical, layout::Axis::horizontal}) {
        const bool vertical = axis == layout::Axis::vertical;
        auto slider = std::make_shared<ui::Slider>(L"Range", 0, 100, 50, 1, 10, axis);
        look.apply(*slider);
        ElementTree range(slider);
        range.set_background(0x202020);
        range.set_viewport(vertical ? layout::Size{44, 180} : layout::Size{180, 44});
        require(pixel(app, range, vertical ? 22 : 50, vertical ? 130 : 22) == look.tokens().accent,
                "Missing range fill");
        if (look.transparent()) {
            const float x = vertical ? 22.f : 90.f, y = vertical ? 90.f : 22.f;
            require(pixel(app, range, x, y) == 0xffffff && pixel(app, range, x, y - 5) < 0xaaaaaa,
                    "The resting glass thumb needs a contrasting edge");
        }
        for (float end : {0.f, 179.f}) {
            const layout::Point at = vertical ? layout::Point{22, end} : layout::Point{end, 22};
            range.pointer({PointerEvent::Kind::down, at, PointerEvent::Button::left});
            require(pixel(app, range, at.x, at.y) < 0x404040, "Pressed thumb clipped at the end stop");
            range.pointer({PointerEvent::Kind::up, at, PointerEvent::Button::left});
        }
        auto splitter = std::make_shared<ui::Splitter>(L"Width", 0, 100, 50, axis);
        look.apply(*splitter);
        ElementTree divider(splitter);
        divider.set_viewport({15, 15});
        divider.set_background(0x202020);
        const auto idle = pixel(app, divider, 7, 7);
        require(idle == look.colors().separator, "Missing divider");
        splitter->set_enabled(false);
        require(pixel(app, divider, 7, 7) == idle, "Disabled divider stood out more than the idle divider");
        Theme{Appearance{.highContrast = true, .colors = {.grayText = 0x577799}}}.apply(*splitter);
        require(pixel(app, divider, 7, 7) == 0x577799, "Disabled divider lost its system contrast color");
    }
}

void controls_gallery(Application& app) {
    for (bool dark : {false, true}) {
        Theme look{Appearance{.dark = dark, .animations = false}};
        auto content = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::stack});
        auto button = std::make_shared<ui::Button>(L"Save", [] {});
        auto toggle = std::make_shared<ui::Toggle>(L"Night");
        auto radio = std::make_shared<ui::RadioGroup>(L"Quality", std::vector<std::wstring>{L"Original", L"HD"}, 1);
        auto slider = std::make_shared<ui::Slider>(L"Exposure", 0, 100, 50);
        auto picker = std::make_shared<ui::Dropdown>(L"Look", ui::Items::strings({L"System", L"Light", L"Dark"}));
        content->add(button);
        content->add(toggle);
        content->add(radio);
        content->add(slider);
        content->add(picker);
        auto host = std::make_shared<ui::PopupHost>(content);
        look.apply_tree(*host);
        look.apply(*toggle, liquidglass::ToggleStyle::toggleSwitch);
        ElementTree tree(host);
        tree.set_viewport({240, 460});
        tree.set_background(look.colors().window);
        (void)pixel(app, tree, 18, 22);
        require(radio->selected() == 1 && slider->tokens() == look.tokens(), "Tree styling lost control state");
        const auto box = toggle->viewport_bounds();
        const auto send = [&](PointerEvent::Kind kind, float x) {
            tree.pointer({kind, {box.x + x, box.y + box.height / 2}, PointerEvent::Button::left});
        };
        send(PointerEvent::Kind::down, 22);
        send(PointerEvent::Kind::move, 44);
        require(toggle->drag_position() == 1 && !toggle->checked(), "Switch lost its drag preview");
        (void)pixel(app, tree, 40, box.y + 22, 144);
        send(PointerEvent::Kind::up, 44);
        require(toggle->checked(), "Switch did not commit");
        look.apply(*toggle);
        send(PointerEvent::Kind::down, 22);
        send(PointerEvent::Kind::move, 44);
        require(!toggle->drag_position(), "Check box retained switch travel");
        send(PointerEvent::Kind::up, 44);
        picker->set_selected(0);
        require(picker->open(), "Opening a hosted picker");
        (void)pixel(app, tree, 100, 260);
        tree.key({VK_DOWN, true});
        tree.key({VK_ESCAPE, true});
        require(!picker->expanded() && picker->selected() == 0, "Escape committed a menu preview");
        app.graphics().recreate();
        (void)pixel(app, tree, 100, 22);
    }
}

// A sibling outside the button changes the reflection near its right edge.
// Inspect the actual clipped window paint before Composition closes the atlas.
struct Scene final : Element {
    Scene() : Element(ElementLayout{ElementLayout::Kind::canvas}) {}
    unsigned patch{0x1055dc}, rim{};
    unsigned visits{};
    D2D1_RECT_F update{};
    void paint(ScopedSurfaceDraw& draw) override {
        draw.context()->FillRectangle({0, 0, 600, 180}, draw.solid_brush(0x202020));
        draw.context()->FillRectangle({150, 54, 208, 86}, draw.solid_brush(patch));
    }
    void paint_over(ScopedSurfaceDraw& draw) override {
        const auto bounds = draw.update_bounds();
        update = bounds;
        if (bounds.left > 132 || bounds.right <= 132 || bounds.top > 70 || bounds.bottom <= 70) { return; }
        auto* dc = draw.context().get();
        float dpi, unused;
        dc->GetDpi(&dpi, &unused);
        const auto [x, y] = draw.update_offset();
        const UINT left = x + UINT((132 - bounds.left) * dpi / 96);
        const UINT top = y + UINT((70 - bounds.top) * dpi / 96);
        wil::com_ptr<ID2D1Image> target;
        dc->GetTarget(target.put());
        wil::com_ptr<ID2D1Bitmap1> copy;
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                                    dc->GetPixelFormat());
        THROW_IF_FAILED(dc->CreateBitmap({1, 1}, nullptr, 0, props, copy.put()));
        const D2D1_RECT_U area{left, top, left + 1, top + 1};
        THROW_IF_FAILED(dc->Flush());
        THROW_IF_FAILED(copy->CopyFromBitmap(nullptr, target.query<ID2D1Bitmap1>().get(), &area));
        D2D1_MAPPED_RECT data;
        THROW_IF_FAILED(copy->Map(D2D1_MAP_OPTIONS_READ, &data));
        rim = *reinterpret_cast<const unsigned*>(data.bits);
        THROW_IF_FAILED(copy->Unmap());
        ++visits;
    }
};

void embedded(Application& app) {
    const Theme theme{Appearance{.animations = false}};
    if (!theme.transparent()) { return; }
    auto root = std::make_shared<Scene>();
    auto source = ui::Items::strings({L"Row"});
    source.content = [&](std::size_t) {
        auto item = std::make_shared<ui::Button>(L"Details", [] {});
        theme.apply(*item);
        return item;
    };
    auto list = std::make_shared<ui::List>(L"Files", std::move(source), 60, 60);
    list->set_preferred_size({140, 60});
    list->set_offset({30, 30});
    root->add(list);
    ElementWindow window(app, L"Row backdrop", 600, 180, root);
    theme.apply(window);
    window.show(SW_SHOWNOACTIVATE);
    UpdateWindow(window.hwnd());
    window.invalidate({180, 50, 6, 6});
    UpdateWindow(window.hwnd());
    window.rethrow_callback_error();
    require(root->update.left < 30 && root->update.right > 220, "Missed a lens in a realized list row");
    list->set_items(ui::Items::strings({L"Plain"}));
    window.invalidate();
    UpdateWindow(window.hwnd());
    window.invalidate({180, 50, 6, 6});
    UpdateWindow(window.hwnd());
    window.rethrow_callback_error();
    require(root->update.left > 170, "Recycled row still expanded damage");

    auto editor = std::make_shared<TextBox>(TextBox::Options{.name = L"Filter"});
    ui::AutoSuggest suggestions(window, editor, [](std::wstring, ui::AutoSuggest::Reply send) { send({L"London"}); });
    theme.apply(suggestions);
    require(suggestions.popup().tokens().background == theme.colors().menu, "Suggestion menu did not inherit style");
}

void reflections(Application& app) {
    auto scene = std::make_shared<Scene>();
    auto lens = std::make_shared<ui::Button>(L"", [] {});
    lens->set_offset({60, 40});
    lens->set_preferred_size({80, 60});
    scene->add(lens);
    auto second = std::make_shared<ui::Button>(L"", [] {});
    second->set_offset({225, 40});
    second->set_preferred_size({80, 60});
    scene->add(second);
    ElementWindow window(app, L"Live backdrop", 600, 180, scene);
    const Theme theme{Appearance{.animations = false}, liquidglass::Material::clear};
    theme.apply(window);
    window.show(SW_SHOWNOACTIVATE);
    auto paint = [&] {
        UpdateWindow(window.hwnd());
        window.rethrow_callback_error();
    };
    paint();
    window.invalidate({25, 65, 4, 4});
    paint();
    if (theme.transparent()) {
        require(scene->update.right >= 390 && scene->update.right < 550, "Incorrect chain of affected lenses");
    } else {
        std::cout << "Windows transparency disabled, checking opaque fallback\n";
    }
    const auto before = scene->rim;
    scene->patch = 0xfa3b16;
    window.invalidate({150, 54, 58, 32});
    paint();
    const auto changed = scene->rim;
    window.invalidate();
    paint();
    require(changed == scene->rim, "Partial update left a seam in the reflection");
    if (theme.transparent()) { require(before != changed, "Neighbouring color change left a stale reflection"); }
    const auto visits = scene->visits;
    window.invalidate({510, 40, 4, 4});
    paint();
    require(scene->visits == visits, "Unrelated damage reached the lens");

    Theme{Appearance{}, liquidglass::Material::opaque}.apply(window);
    window.invalidate();
    paint();
    const auto opaque = scene->visits;
    window.invalidate({150, 54, 58, 32});
    paint();
    require(scene->visits == opaque, "Changing to opaque left a damage expander installed");
}

void progress_size() {
    const Theme theme{Appearance{.animations = false}};
    auto stack = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::stack});
    auto bar = std::make_shared<ui::Progress>(L"Copy", 0, 100, 50);
    stack->add(bar);
    ElementTree tree(stack);
    tree.set_viewport({160, 96});
    theme.apply(*bar, liquidglass::ProgressStyle::ring);
    tree.update_layout();
    require(bar->bounds().height == 32, "The default ring collapsed to the bar height");
    theme.apply(*bar);
    tree.update_layout();
    require(bar->bounds().height == 4, "Restyling the ring left a tall bar");
}

void progress_contrast(Application& app) {
    // In a contrast theme the highlight and window text can both be bright.
    const Appearance hc{.highContrast = true, .colors = {.window = 0x131326, .windowText = 0xffffff,
        .buttonFace = 0x282828, .buttonText = 0xbbbbbb, .highlight = 0xffee32, .highlightText = 0}};
    const Theme theme{hc};
    auto bar = std::make_shared<ui::Progress>(L"Copy", 0, 100, 50);
    ElementTree tree(bar);
    theme.apply(*bar);
    tree.set_viewport({100, 12});
    require(pixel(app, tree, 25, 6) == hc.colors.highlight && pixel(app, tree, 75, 6) == hc.colors.window &&
            pixel(app, tree, 75, 4) == hc.colors.windowText, "Contrast bar needs a hollow track");
    theme.apply(*bar, liquidglass::ProgressStyle::ring);
    tree.set_viewport({40, 40});
    require(pixel(app, tree, 38, 20) == hc.colors.highlight && pixel(app, tree, 2, 20) == hc.colors.window &&
            pixel(app, tree, 0, 20) > 0xaaaaaa, "Contrast ring needs a hollow track");
}

void pump(int delay) {
    auto clock = std::make_shared<Element>();
    ElementTree signals(clock);
    signals.set_viewport({1, 1});
    (void)signals.take_dirty_bounds();
    liquidglass::detail::Motion wake{true};
    wake.request([&] { clock->invalidate(); }, delay);
    next_frame(signals);
}

void progress(Application& app) {
    auto bar = std::make_shared<ui::Progress>(L"Copy", 20, 80, 50);
    ElementTree tree(bar);
    tree.set_viewport({100, 12});
    const Theme look{Appearance{.animations = false}};
    look.apply(*bar);
    require(pixel(app, tree, 25, 6) == look.tokens().accent &&
            pixel(app, tree, 70, 6) == look.colors().track &&
            pixel(app, tree, 98, 6) == look.tokens().accent, "Progress track or stop indicator");
    tree.set_viewport({40, 40});
    look.apply(*bar, liquidglass::ProgressStyle::ring);
    require(pixel(app, tree, 38, 20) == look.tokens().accent &&
            pixel(app, tree, 2, 20) != look.tokens().accent, "Ring range or direction");
    bar->set_value(std::nullopt);
    require(pixel(app, tree, 20, 20) == look.tokens().accent, "Stationary busy cue");
    for (auto style : {liquidglass::ProgressStyle::bar, liquidglass::ProgressStyle::ring}) {
        Theme{Appearance{}}.apply(*bar, style);
        (void)tree.take_dirty_bounds();
        pixel(app, tree, 20, 2);
        next_frame(tree);
        bar->set_enabled(false);
        pixel(app, tree, 20, 20);
        (void)tree.take_dirty_bounds();
        pump(64);
        require(!tree.take_dirty_bounds(), "Disabled busy progress kept requesting frames");
        bar->set_enabled(true);
        (void)tree.take_dirty_bounds();
        pixel(app, tree, 20, 2);
        next_frame(tree);
    }
    bar->set_value(20);
    require(pixel(app, tree, 20, 2) != look.tokens().accent, "Busy motion ran into an empty ring");
}

void disabled_rich_text(Application& app) {
    [&]<class Options>(Options options) {
        if constexpr (requires { options.richText; }) {
            options.richText = true;
            auto box = std::make_shared<TextBox>(options);
            box->set_rtf(R"({\rtf1\ansi{\colortbl;\red255\green0\blue0;}\cf1\fs36\b WWW})");
            Theme{Appearance{.dark = true}}.apply(*box);
            ElementTree tree(box);
            tree.set_viewport({220, 72});
            const auto ink = [&] {
                return pixel(app, tree, 6, 6, 96, 180, 60);
            };
            const auto enabled = ink();
            box->set_enabled(false);
            const auto dim = ink();
            require((dim >> 16) > (dim & 255) + 30 && (dim >> 16) < (enabled >> 16),
                    "Disabling rich text should dim the red text without recoloring it");
            Theme{Appearance{.highContrast = true, .colors = {.grayText = 0x00ff00}}}.apply(*box);
            const auto contrast = ink();
            require((contrast >> 16) > 220 && (contrast & 255) < 60, "High contrast hid the rich text");
        }
    }(TextBox::Options{});
}

void editing(Application& app) {
    TextBox::Options options{.name = L"Name", .maxLength = 16, .placeholder = L"Type a name"};
    auto box = std::make_shared<TextBox>(options, L"London");
    box->select(1, 3);
    const Theme theme{Appearance{.dark = true}};
    theme.apply(*box);
    require(box->text() == L"London" && box->selection().start == 1 && box->selection().end == 3 &&
            box->options().maxLength == 16, "Styling replaced the editor state");
    ElementTree tree(box);
    tree.set_viewport({200, 72});
    tree.focus(box.get());
    require(pixel(app, tree, 100, 8) == theme.tokens().accent &&
            pixel(app, tree, 100, 63) == theme.tokens().accent, "The focus outline is missing");
    box->set_enabled(false);
    require(pixel(app, tree, 100, 63) == theme.tokens().disabled, "Disabled outline");
    box->set_text(L"");
    require(box->options().placeholder == options.placeholder && box->text().empty(), "Hint became a value");
}

void keyboard_focus(Application& app) {
    const Theme theme{Appearance{.highContrast = true, .colors = {.window = 0x111111, .windowText = 0xffffff,
        .buttonFace = 0xffffff, .buttonText = 0, .highlight = 0x003399, .highlightText = 0xffffff}}};
    const auto check = [&](const auto& view, const char* failure) {
        ElementWindow window(app, L"Keyboard focus", 200, 120, view);
        theme.apply(window);
        auto& tree = window.elements();
        tree.set_viewport({180, 96});
        const auto idle = pixel(app, tree, 80, 0);
        tree.focus(view.get());
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_SHIFT, 0);
        require(view->focus_visible() && pixel(app, tree, 80, 0) != idle, failure);
        if (view->scroll_limit() > 0) {
            // A focus ring must stay visible even if the idle scrollbar fades.
            Theme{Appearance{.animations = true}}.apply(*view);
            require(pixel(app, tree, 80, 0) != idle, "The focus ring faded with the scrollbar");
        }
        if (auto* list = dynamic_cast<ui::List*>(view.get()); list && list->items().count) {
            require(!list->current() && !list->selected(), "Keyboard focus selected a row");
            (void)tree.take_dirty_bounds();
            tree.key({VK_DOWN, true});
            require(list->current() && pixel(app, tree, 80, 0) == idle, "List kept a second outline after navigation");
            const auto damage = tree.take_dirty_bounds();
            require(damage && damage->height >= 96, "The old list outline was only partially cleared");
        }
        if constexpr (requires { view->set_overlay_renderer({}); }) {
            if (view->scroll_limit() == 0) { return; }
            theme.apply(*view);
            require(pixel(app, tree, 177, 14) != pixel(app, tree, 177, 70),
                    "The focus border covered the scrollbar thumb");
            view->set_scrollbar(false);
            require(pixel(app, tree, 80, 0) != idle, "Hiding the scrollbar hid the focus ring");
            view->set_scrollbar(true);
            tree.set_viewport({180, 400});
            require(pixel(app, tree, 80, 0) != idle && view->scroll_limit() == 0,
                    "The focus ring disappeared when the content fit");
            tree.focus(nullptr);
            require(pixel(app, tree, 80, 0) == idle, "The scroll view kept its focus ring after losing focus");
        }
    };
    check(std::make_shared<ui::List>(L"Empty", ui::Items::strings({}), 36, 96), "Empty list lost focus");
    check(std::make_shared<ui::List>(L"Files", ui::Items::strings({L"A", L"B"}), 36, 96),
          "Unselected list lost focus");
    auto view = std::make_shared<ui::ScrollView>(L"Page");
    auto content = std::make_shared<Panel>([](ScopedSurfaceDraw& draw, layout::Size size) {
        draw.context()->FillRectangle({0, 0, size.width, size.height}, draw.solid_brush(0x111111));
    });
    content->set_preferred_size({180, 400});
    view->set_content(content);
    check(view, "Opaque content hid the scroll view focus ring");
}

void scrollbars(Application& app) {
    for (auto axis : {layout::Axis::vertical, layout::Axis::horizontal}) {
        const bool vertical = axis == layout::Axis::vertical;
        auto view = std::make_shared<ui::ScrollView>(L"Files", axis, 100);
        auto content = std::make_shared<Element>();
        content->set_preferred_size({400, 400});
        view->set_content(content);
        Theme{Appearance{}}.apply(*view);
        ElementTree tree(view);
        tree.set_background(0xffffff);
        tree.set_viewport({100, 100});
        auto thumb = [&](float across) { return pixel(app, tree, vertical ? across : 10, vertical ? 10 : across); };
        const bool autoHide = liquidglass::detail::auto_hide_scrollbars();
        require((thumb(97) == 0xffffff) == autoHide, "The idle scrollbar ignored the Windows preference");
        tree.pointer({PointerEvent::Kind::move, vertical ? layout::Point{96, 10} : layout::Point{10, 96}});
        (void)tree.take_dirty_bounds();
        require(thumb(94) == 0xffffff, "The scrollbar expanded in a single frame");
        const auto deadline = GetTickCount64() + 3000;
        do {
            next_frame(tree);
            require(GetTickCount64() < deadline, "Scrollbar did not expand");
        } while (thumb(94) == 0xffffff);
        if (vertical && autoHide) {
            // Hold the pointer still longer than the hide delay, without any paints.
            Theme{Appearance{}}.apply(*view);
            require(thumb(97) != 0xffffff, "The hovered scrollbar disappeared");
            pump(950);
            tree.pointer_leave();
            thumb(97);
            pump(250);
            require(thumb(97) != 0xffffff, "The fade started before the hold after leaving");
            const auto limit = GetTickCount64() + 3000;
            do {
                next_frame(tree);
                require(GetTickCount64() < limit, "The idle scrollbar did not fade");
            } while (thumb(97) != 0xffffff);
            // An eight-bit pixel can round to white before the curve reaches zero.
            // Finish the transition, then verify a settled paint asks for no more frames.
            pump(liquidglass::detail::fast);
            require(thumb(97) == 0xffffff, "The scrollbar returned without input");
            (void)tree.take_dirty_bounds();
            pump(64);
            require(!tree.take_dirty_bounds(), "An idle scrollbar kept scheduling repaint");
        }
        tree.pointer_leave();
        Theme{Appearance{.animations = false}}.apply(*view);
        require(thumb(94) == 0xffffff && thumb(97) != 0xffffff, "Reduced motion hid the thin scrollbar");
    }
}

void menu_shortcuts(Application& app) {
    const Theme theme{Appearance{.dark = true, .animations = false}, liquidglass::Material::opaque};
    auto items = ui::Items::strings({L"Save"});
    items.accelerator = [](std::size_t) { return L"Ctrl+S"; };
    auto menu = std::make_shared<ui::Menu>(L"File", std::move(items));
    auto panel = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::canvas});
    menu->set_preferred_size({200, 44});
    menu->set_offset({20, 10});
    panel->add(menu);
    ElementTree tree(std::make_shared<ui::PopupHost>(panel));
    tree.set_viewport({260, 200});
    tree.set_background(theme.colors().window);
    theme.apply(*menu);
    tree.update_layout();
    require(menu->open(), "The shortcut menu did not open");
    const auto row = menu->popup().viewport_bounds();
    require(pixel(app, tree, row.x + 120, row.y + 6, 96, 68, 24) > theme.colors().secondary,
            "The shortcut used dim secondary text on a popup");
    menu->close();
}

void popup_row_focus(Application& app, const Theme& theme, const ui::Items& items) {
    auto field = std::make_shared<ui::Dropdown>(L"City", items);
    field->set_selected(0);
    auto stack = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::stack});
    stack->add(field);
    ElementWindow window(app, L"Popup", 180, 230, std::make_shared<ui::PopupHost>(stack));
    theme.apply(*field);
    auto& tree = window.elements();
    tree.set_viewport({180, 230});
    tree.update_layout();
    tree.focus(field.get());
    SendMessageW(window.hwnd(), WM_KEYDOWN, VK_SHIFT, 0);
    require(field->open(), "Dropdown did not open");
    const auto& popup = field->popup();
    auto check = [&](std::size_t current) {
        tree.update_layout();
        require(popup.current() == current, "Wrong current row");
        const auto b = popup.viewport_bounds();
        for (UINT dpi : {96u, 192u}) {
            for (std::size_t i : {0u, 1u}) {
                const auto y = b.y + popup.row_bounds(i).y + 3;
                const auto edge = pixel(app, tree, b.x + 70, y, dpi);
                require(edge == (i == current ? 0xffffffu : 0x404040u),
                        "The popup focus cue did not follow the current row over opaque content");
            }
        }
    };
    check(0);
    SendMessageW(window.hwnd(), WM_KEYDOWN, VK_DOWN, 0);
    check(1);
    SendMessageW(window.hwnd(), WM_KEYDOWN, VK_ESCAPE, 0);
    require(!field->expanded() && field->selected() == 0, "Escape committed the preview");
}

void dropdown_size(Application&) {
    auto measure = [](const wchar_t* name, float scale) {
        auto field = std::make_shared<ui::Dropdown>(name, ui::Items::strings({L"Small"}));
        field->set_selected(0);
        field->set_preferred_size({120, 32});
        Theme{Appearance{.textScale = scale}}.apply(*field);
        ElementTree tree(field);
        tree.set_viewport({800, 200});
        tree.update_layout();
        const auto selected = field->desired_size();
        if (*name) {
            field->set_selected({});
            tree.update_layout();
            require(field->desired_size().width > selected.width, "Clearing the selection clipped the placeholder");
            field->set_selected(0);
            tree.update_layout();
            require(field->desired_size().width == selected.width, "The hidden placeholder kept its width");
            field->set_items(ui::Items::strings({L"Large"}));
            tree.update_layout();
            require(field->desired_size().width > selected.width, "Replacing items clipped the placeholder");
        }
        return selected;
    };
    constexpr auto name = L"Choose the document typography";
    const auto normal = measure(name, 1);
    const auto large = measure(L"", 2.25f);
    require(large.width > normal.width, "The minimum dropdown width ignored text scaling");
    require(normal.width == 120 && large.width == measure(name, 2.25f).width,
            "An accessible name widened the selected field");
    require(large.height > normal.height && large.height >= 48,
            "A dropdown without a name clipped its scaled selection");
}

void row_focus(Application& app) {
    const Theme theme{Appearance{.highContrast = true, .colors = {.window = 0, .windowText = 0xffffff,
        .buttonFace = 0, .buttonText = 0xffffff, .highlight = 0x003399, .highlightText = 0xffffff}}};
    auto items = ui::Items::strings({L"London", L"Paris"});
    items.content = [](std::size_t) {
        return std::make_shared<Panel>([](ScopedSurfaceDraw& draw, layout::Size size) {
            draw.context()->FillRectangle({0, 0, size.width, size.height}, draw.solid_brush(0x404040));
        });
    };
    [&](const auto& list) {
        ElementWindow window(app, L"Rows", 200, 100, list);
        theme.apply(window);
        auto& tree = window.elements();
        tree.set_viewport({180, 96});
        tree.focus(list.get());
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_HOME, 0);
        require(list->focus_visible() && list->current() == 0, "The first row did not become current");
        if constexpr (requires { list->set_row_renderer({}, {}); }) {
            require(pixel(app, tree, 70, 3) == 0xffffff && pixel(app, tree, 70, 20) == 0x404040,
                    "Opaque content covered the current row's focus ring");
            SendMessageW(window.hwnd(), WM_KEYDOWN, VK_DOWN, 0);
            require(list->current() == 1 && pixel(app, tree, 70, 3) == 0x404040 &&
                    pixel(app, tree, 70, 43) == 0xffffff, "The focus ring did not follow the current row");
            popup_row_focus(app, theme, items);
            list->set_row_renderer({});
            require(pixel(app, tree, 70, 43) == 0x404040, "Replacing the row renderer kept the theme's focus ring");
            theme.apply(*list);
        }
        list->set_items(ui::Items::strings({L"London"}));
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_HOME, 0);
        require(pixel(app, tree, 70, 3) == 0xffffff, "A row without content lost its focus ring");
    }(std::make_shared<ui::List>(L"Cities", items, 40, 96));
}

void rows(Application& app) {
    const Theme theme{Appearance{.animations = false}};
    auto list = std::make_shared<ui::List>(L"Cities",
        ui::Items{10000, [](std::size_t i) { return std::to_wstring(i); }}, 48, 144);
    list->select(0);
    theme.apply(*list);
    ElementTree tree(list);
    tree.set_viewport({240, 144});
    tree.set_background(theme.colors().window);
    require(pixel(app, tree, 120, 24) == theme.colors().selection &&
            list->realized_count() < 10, "Selection fill or virtualization");
    list->set_items(ui::Items::strings({L"London", L"Prague"}));
    list->select(1);
    require(pixel(app, tree, 120, 72) == theme.colors().selection, "Selection after replacing rows");
    Theme{Appearance{.highContrast = true,
        .colors = {.window = 0x111111, .windowText = 0xffffff, .buttonFace = 0xffffff, .buttonText = 0}}}.apply(*list);
    tree.set_background(0x111111);
    require(pixel(app, tree, 16, 6, 96, 100, 36) > 0xaaaaaa, "Contrast list label on the window surface");
    theme.apply(*list);
    app.graphics().recreate();
    require(pixel(app, tree, 120, 72) == theme.colors().selection, "Selection after device loss");
}

void window_theme(Application& app) {
    auto panel = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::stack});
    auto title = std::make_shared<Text>(L"Glass", Text::Style{.wrap = true});
    auto button = std::make_shared<ui::Button>(L"Apply", [] {});
    panel->add(title);
    panel->add(button);
    ElementWindow window(app, L"Theme", 260, 140, panel);
    Theme theme{Appearance{.dark = true, .textScale = 1.25f}};
    theme.apply(window);
    require(button->tokens() == theme.tokens() && title->style().fontSize == 20, "Tree styling");
    theme.apply(*title, liquidglass::TextStyle::headline);
    require(title->style().fontSize == 40 && title->style().wrap &&
            title->style().foreground == theme.colors().text, "Headline or application wrapping");
    Theme{Appearance{.highContrast = true, .colors = {.windowText = 0x258799}}}.apply(window);
    require(title->style().foreground == 0x258799, "High contrast text");

    auto save = std::make_shared<ui::Button>(L"Save", [] {});
    ElementWindow pane(app, L"Pane", 120, 60, save, window.hwnd());
    theme.apply(pane);
    require(save->tokens() == theme.tokens(), "Child window styling");
}
template<class Menu = ui::ContextMenu>
void menu_size([[maybe_unused]] Application& app) {
    if constexpr (requires(Menu& menu) { menu.set_measure({}); }) {
        ElementWindow owner(app, L"Menu size", 240, 160, std::make_shared<Element>());
        owner.show(SW_SHOWNORMAL);
        UpdateWindow(owner.hwnd());
        auto items = ui::Items::strings({L"Print", L"", L"Settings"});
        items.separator = [](std::size_t i) { return i == 1; };
        items.label = [label = items.label](std::size_t i) {
            require(i != 1, "Menu measured a separator label");
            return label(i);
        };
        Menu menu(L"Commands", items);
        const auto size = [&] {
            require(menu.show(owner, {10, 10}), "Context menu did not open");
            const auto row = menu.list().row_bounds(0);
            if (!items.height) {
                require(menu.list().row_bounds(1).height == ui::List::separatorHeight, "Menu resized a separator");
            }
            menu.close();
            return row;
        };
        Theme{Appearance{}}.apply(menu);
        const auto normal = size();
        const Theme large{Appearance{.textScale = 2.25f}};
        large.apply(menu);
        const auto scaled = size();
        require(scaled.height > normal.height, "Menu rows did not grow with the text");
        items.accelerator = [](std::size_t) { return std::wstring{L"Ctrl+F12"}; };
        menu.set_items(items);
        const auto shortcut = size();
        require(shortcut.width > scaled.width, "Menu did not reserve shortcut space");
        items.checked = [](std::size_t) { return true; };
        menu.set_items(items);
        const auto checked = size();
        require(checked.width > shortcut.width, "Menu did not reserve the check column");
        items.level = [](std::size_t) { return std::size_t{1}; };
        menu.set_items(items);
        require(size().width > checked.width, "Menu did not reserve tree indentation");
        items.height = [](std::size_t) { return 28.f; };
        menu.set_items(items);
        require(size().height == 28, "The theme replaced an explicit row height");
    }
}

void desktop(Application& app) {
    const Theme theme{Appearance{}};
    auto panel = std::make_shared<Element>(ElementLayout{ElementLayout::Kind::canvas});
    auto field = std::make_shared<ui::Dropdown>(L"Theme", ui::Items::strings({L"Light", L"Dark", L"System"}));
    field->set_preferred_size({160, 64});
    field->set_offset({20, 32});
    field->set_selected(1);
    panel->add(field);
    ElementWindow window(app, L"Glass menus", 260, 300, panel);
    theme.apply(window);
    window.show(SW_SHOWNORMAL);
    UpdateWindow(window.hwnd());
    for (bool enabled : {true, false}) {
        Theme{Appearance{.dark = enabled, .animations = enabled}}.apply(*field);
        require(window.focus_element(*field) && field->open(), "Opening a detached popup");
        auto* popup = field->popup_window();
        require(popup && popup->is_open() && field->focused(), "Popup lost keyboard ownership");
        const auto frameRoot = popup->composition_target().root().Parent();
        require(frameRoot != nullptr, "Missing popup underlay");
        const auto surface = frameRoot.Children().First().Current().as<composition::SpriteVisual>();
        const auto fill = surface.Brush().as<composition::CompositionColorBrush>().Color();
        const auto rgb = (std::uint32_t(fill.R) << 16) | (std::uint32_t(fill.G) << 8) | fill.B;
        require(rgb == field->popup().tokens().background, "Reopening kept the previous popup color");
        const auto list = field->popup().viewport_bounds();
        require(std::abs(list.width - 160) <= 1 && std::abs(list.height - 108) <= 1, "Detached list geometry");
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_DOWN, 0);
        SendMessageW(window.hwnd(), WM_KEYDOWN, VK_ESCAPE, 0);
        require(!field->expanded() && field->selected() == 1, "Escape accepted an uncommitted selection");
    }
    ui::ContextMenu menu(L"Commands", ui::Items::strings({L"Copy", L"Paste"}), 48);
    theme.apply(menu);
    require(menu.show(window, {20, 80}) && menu.list().tokens().background == theme.colors().menu,
            "Menu did not inherit the popup surface");
    menu.close();
}
}

int main(int argc, char** argv) try {
    const std::string_view mode = argc > 1 ? argv[1] : "";
    Application app{mode == "--warp" || mode == "--desktop-warp"};
    if (mode.starts_with("--desktop")) {
        reflections(app);
        embedded(app);
        menu_size(app);
        desktop(app);
    } else {
        motion();
        motion_lifetime();
        tiles(app);
        transparent_labels(app);
        slider_rim(app);
        disabled_button(app);
        switch_contrast(app);
        slider_contrast(app);
        variants(app);
        keyboard_focus(app);
        scrollbars(app);
        controls_gallery(app);
        progress_size();
        progress_contrast(app);
        progress(app);
        disabled_rich_text(app);
        editing(app);
        menu_shortcuts(app);
        dropdown_size(app);
        row_focus(app);
        rows(app);
        window_theme(app);
    }
    app.close();
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
