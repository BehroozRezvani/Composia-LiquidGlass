#include "Stage.hpp"
#include <composia/ElementAccessibility.hpp>
#include <wincodec.h>
#include <iostream>
#include <cmath>

using namespace vista;

namespace {
void check(bool value, const char* message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

void save(const wchar_t* name, ID2D1Bitmap1& pixels) {
    wil::com_ptr<IWICImagingFactory> wic;
    THROW_IF_FAILED(
        CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put())));
    wil::com_ptr<IWICStream> stream;
    THROW_IF_FAILED(wic->CreateStream(stream.put()));
    THROW_IF_FAILED(stream->InitializeFromFilename(name, GENERIC_WRITE));
    wil::com_ptr<IWICBitmapEncoder> encoder;
    THROW_IF_FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, encoder.put()));
    THROW_IF_FAILED(encoder->Initialize(stream.get(), WICBitmapEncoderNoCache));
    wil::com_ptr<IWICBitmapFrameEncode> frame;
    THROW_IF_FAILED(encoder->CreateNewFrame(frame.put(), nullptr));
    THROW_IF_FAILED(frame->Initialize(nullptr));
    const auto size = pixels.GetPixelSize();
    THROW_IF_FAILED(frame->SetSize(size.width, size.height));
    auto format = GUID_WICPixelFormat32bppBGRA;
    THROW_IF_FAILED(frame->SetPixelFormat(&format));
    D2D1_MAPPED_RECT data;
    THROW_IF_FAILED(pixels.Map(D2D1_MAP_OPTIONS_READ, &data));
    const auto unmap = wil::scope_exit([&] { LOG_IF_FAILED(pixels.Unmap()); });
    THROW_IF_FAILED(frame->WritePixels(size.height, data.pitch, data.pitch * size.height, data.bits));
    THROW_IF_FAILED(frame->Commit());
    THROW_IF_FAILED(encoder->Commit());
}

std::uint32_t render(Application& app, ElementTree& tree, UINT w, UINT h, UINT dpi,
                     const wchar_t* file = nullptr, bool grayscale = false,
                     std::optional<D2D1_POINT_2U> probe = {}) {
    using namespace winrt::Windows::Graphics::DirectX;
    auto& graphics = app.graphics();
    tree.set_viewport({w * 96.f / dpi, h * 96.f / dpi});
    tree.update_layout();
    auto surface = graphics.composition_device().CreateDrawingSurface(
        {float(w), float(h)}, DirectXPixelFormat::B8G8R8A8UIntNormalized, DirectXAlphaMode::Premultiplied);
    ScopedSurfaceDraw draw{surface, graphics, dpi};
    tree.paint(draw);
    if (!file && !grayscale && !probe) {
        draw.finish();
        return 0;
    }
    auto* dc = draw.context().get();
    wil::com_ptr<ID2D1Bitmap1> copy;
    const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                               dc->GetPixelFormat());
    THROW_IF_FAILED(dc->CreateBitmap({w, h}, nullptr, 0, props, copy.put()));
    const auto [x, y] = draw.update_offset();
    const D2D1_RECT_U rect{UINT(x), UINT(y), UINT(x) + w, UINT(y) + h};
    dc->PopAxisAlignedClip();
    const HRESULT copied = copy->CopyFromRenderTarget(nullptr, dc, &rect);
    dc->PushAxisAlignedClip(draw.update_bounds(), D2D1_ANTIALIAS_MODE_ALIASED);
    THROW_IF_FAILED(copied);
    draw.finish();
    if (grayscale && !app.appearance().highContrast) {
        D2D1_MAPPED_RECT mapped;
        THROW_IF_FAILED(copy->Map(D2D1_MAP_OPTIONS_READ, &mapped));
        const auto* corner = mapped.bits + (h - 10) * mapped.pitch + (w - 10) * 4;
        const bool gray = std::abs(corner[0] - corner[2]) < 3;
        THROW_IF_FAILED(copy->Unmap());
        check(gray, "The filtered image did not cover the high-DPI viewport");
    }
    if (file) {
        save(file, *copy.get());
    }
    if (!probe) { return 0; }
    D2D1_MAPPED_RECT data;
    THROW_IF_FAILED(copy->Map(D2D1_MAP_OPTIONS_READ, &data));
    const auto value = reinterpret_cast<const std::uint32_t*>(data.bits + probe->y * data.pitch)[probe->x];
    THROW_IF_FAILED(copy->Unmap());
    return value;
}

void clippedFeedback(Application& app, ElementTree& tree, Stage& stage, const Element& target) {
    using namespace winrt::Windows::Graphics::DirectX;
    auto& graphics = app.graphics();
    const auto surface = graphics.composition_device().CreateDrawingSurface(
        {480, 440}, DirectXPixelFormat::B8G8R8A8UIntNormalized, DirectXAlphaMode::Premultiplied);
    tree.pointer_leave();
    {
        ScopedSurfaceDraw draw{surface, graphics, 96};
        tree.paint(draw);
        draw.finish();
    }
    const auto b = target.viewport_bounds();
    tree.pointer({PointerEvent::Kind::down, {b.x + 20, b.y + 20}, PointerEvent::Button::left});
    const RECT inside{LONG(b.x), LONG(b.y), LONG(b.x + b.width), LONG(b.y + b.height)};
    ScopedSurfaceDraw draw{surface, graphics, 96, inside};
    tree.paint(draw);
    draw.finish();
    check(stage.moving(), "Clipped feedback did not request the area outside the control");
    tree.pointer({PointerEvent::Kind::up, {b.x + 20, b.y + 20}, PointerEvent::Button::left});
}

void knobs() {
    using namespace std::chrono_literals;
    const auto t = Clock::now();
    // A keyboard toggle releases the lens as the knob enters the last
    // eight percent of travel. Check both directions after a long idle.
    Knob automatic;
    automatic.update(0, false, true, 22, t, true);
    for (int direction : {1, 0}) {
        const auto start = t + (direction ? 1s : 3s);
        const auto second = std::chrono::duration_cast<Clock::duration>(1s);
        for (int i = 0; i <= 15; ++i) {
            automatic.update(float(direction), false, true, 22, start + second * i / 60, true);
        }
        check(std::abs(automatic.press.value - .7392f) < .002f, "Switch released a frame late");
        automatic.update(float(direction), false, true, 22, start + 1s, true);
    }

    Knob held;
    held.update(0, true, true, 22, t, true);
    held.update(.5f, true, true, 22, t + 1s, true, true);
    check(std::abs(held.travel.value - .0676f) < .002f, "Drag jumped after an idle hold");
    check(!held.update(.5f, true, true, 22, t + 2s, true, true), "Stationary drag kept animating");
    check(held.travel.value == .5f && held.press.value == 1, "Held switch did not settle at the grab point");
    held.update(1, false, true, 22, t + 2s, true);
    check(held.travel.value == .5f, "Release jumped to the committed value");
    check(!held.update(1, false, true, 22, t + 3s, false) && held.travel.value == 1, "Reduced switch motion");

    for (float end : {0.f, 1.f}) {
        Knob flick;
        flick.update(1 - end, true, true, 22, t, true);
        for (int i = 1; i <= 4; ++i) {
            flick.update(std::lerp(1 - end, end, i / 4.f), true, true, 22, t + i * 16ms, true, true);
        }
        check(std::abs(flick.travel.velocity) > 1, "Flick lost momentum before release");
        bool released = false;
        for (int i = 4; i <= 30; ++i) {
            flick.update(end, false, true, 22, t + i * 16ms, true);
            if (flick.press.target == 0) { released = true; }
            else { check(!released, "Spring overshoot pressed the lens a second time"); }
        }
        check(released, "Flick left the switch pressed");
    }

    for (bool toggle : {false, true}) {
        Knob knob;
        const float span = toggle ? 22.f : 139.f;
        check(!knob.update(0, false, toggle, span, t, true), "Knob moved on first paint");
        const auto flat = knob.lens(22, 25, toggle);
        check(knob.update(1, !toggle, toggle, span, t + 1s, true), "Knob skipped takeoff");
        check(knob.update(1, !toggle, toggle, span, t + 1075ms, true), "Stopped mid-travel");
        check(knob.travel.value > 0 && knob.travel.value < 1, "No travel smoothing");
        check(toggle ? knob.strain == 0 : knob.strain > 0, "Unexpected velocity stretch");
        const auto crossing = knob.lens(22, 25, toggle);
        check(crossing.pressure > 0 && crossing.depth > flat.depth && crossing.inset < flat.inset,
              "Moving lens did not swell and clear");
        knob.update(1, true, toggle, span, t + 1250ms, true);
        check(toggle ? knob.travel.value > 1 : knob.travel.value <= 1, "Wrong travel damping");
        const auto large = knob.lens(22, 25, toggle);
        check(large.inset > large.widening && large.bounds == flat.bounds, "Deformation clipped the thumb");
        knob.update(1, false, toggle, span, t + 2s, true);
        check(!knob.update(1, false, toggle, span, t + 4s, true) && knob.lens(22, 25, toggle) == flat,
              "Knob failed to settle");
        check(!knob.update(0, false, toggle, span, t + 5s, false) && knob.travel.value == 0,
              "Reduced motion delayed a value");
    }
}

void switchDrag(Application& app, bool preview) {
    using Kind = PointerEvent::Kind;
    using Mouse = PointerEvent::Button;
    auto stage = std::make_shared<Stage>(app, false);
    stage->still = true;
    ElementTree tree{std::make_shared<ui::PopupHost>(stage)};
    render(app, tree, 800, 540, 96);
    const auto r = stage->night->viewport_bounds();
    const auto send = [&](Kind kind, float x, std::uint32_t ms) {
        PointerEvent event{kind, {r.x + x, r.y + r.height / 2}, kind == Kind::move ? Mouse::none : Mouse::left};
        event.timeMs = ms;
        return tree.pointer(event);
    };
    const auto sample = [&](const wchar_t* file) {
        return render(app, tree, 800, 540, 96, preview ? file : nullptr, false,
                      D2D1_POINT_2U{UINT(r.x + 14), UINT(r.y + 25)});
    };

    check(send(Kind::down, 22, 0), "Night switch press");
    const auto held = sample(L"SwitchHeld.png");
    check(send(Kind::move, 34, 200) && send(Kind::move, 33, 250), "Night switch drag");
    const auto middle = sample(L"SwitchHalf.png");
    check(stage->night->drag_position() == .5f && !stage->night->checked(), "Preview did not track the thumb");
    if (!app.appearance().highContrast) { check(held != middle, "Dragging did not repaint the switch"); }
    check(send(Kind::move, 95, 500) && stage->night->drag_position() == 1, "Lost captured drag");
    sample(L"SwitchEnd.png");
    check(!stage->night->checked() && !stage->moving(), "Reduced motion delayed the drag or switched early");
    check(send(Kind::up, 95, 650) && stage->night->checked(), "Release beyond the track did not switch on");
    sample(L"SwitchOn.png");
    send(Kind::down, 44, 700);
    send(Kind::move, 24, 950);
    check(tree.key({VK_ESCAPE, true}) && stage->night->checked() && !stage->night->drag_position(),
          "Escape did not restore the committed switch");
    send(Kind::down, 44, 1000);
    send(Kind::move, 57, 1000);
    send(Kind::move, 38, 1020);
    send(Kind::up, 37, 1030);
    check(!stage->night->checked(), "Short flick did not turn off night mode");
}

void menu(Application& app, bool preview) {
    using namespace std::chrono_literals;
    const auto start = Clock::now();
    MenuMotion motion;
    check(motion.update(true, start, true) && motion.opacity(0) == 0, "No menu takeoff");
    motion.update(true, start + 60ms, true);
    motion.update(true, start + 160ms, true);
    const Rect anchor{6, 6, 140, 48}, panel{6, 66, 168, 158};
    const auto together = [&](const glass::Join& shape) {
        return shape.softness > 2 * (shape.panel.y - shape.anchor.y - shape.anchor.height);
    };
    MenuMotion trace;
    trace.update(true, start, true);
    trace.update(true, start + 200ms, true);
    const auto stretched = trace.shape(anchor, panel);
    check(stretched.anchor.y > anchor.y + 4 && together(stretched), "Trigger did not follow the panel");
    trace.update(true, start + 600ms, true);
    check(together(trace.shape(anchor, panel)), "Bridge snapped early");
    trace.update(true, start + 617ms, true);
    check(!together(trace.shape(anchor, panel)), "Bridge failed to detach");
    check(!trace.update(true, start + 1s, true) && trace.shape(anchor, panel).anchor == anchor,
          "Settled trigger kept its pull");
    trace.update(false, start + 1s, true);
    trace.update(false, start + 1035ms, true);
    check(std::abs(trace.opacity(0) - .5f) < .01f, "Closing labels did not fade");
    trace.update(false, start + 1100ms, true);
    check(trace.open > .99f && trace.opacity(0) == 0, "Close skipped the return path");
    trace.update(false, start + 1300ms, true);
    check(trace.open > .55f && trace.open < .59f, "Wrong closing pace");
    check(!trace.update(false, start + 1383ms, true) && trace.open == 0, "Close did not finish");
    const auto joined = motion.shape(anchor, panel);
    check(joined.softness > 0 && joined.panel.height < panel.height, "No stretching menu");
    const float opening = motion.open;
    motion.update(false, start + 160ms, true);
    check(motion.open == opening, "Closing jumped to the fully open shape");
    motion.update(false, start + 220ms, true);
    check(motion.open < opening, "Menu failed to reverse");
    motion.update(true, start + 220ms, true);
    for (auto elapsed = 230ms; elapsed <= 720ms; elapsed += 10ms) {
        motion.update(true, start + elapsed, true);
    }
    check(motion.opacity(0) > motion.opacity(3), "Menu rows did not fade in sequence");
    check(!motion.update(true, start + 4s, true) && motion.opacity(3) == 1, "Menu failed to settle");
    check(!motion.update(false, start + 4s, false) && motion.open == 0, "Reduced close animated");
    check(!motion.update(true, start + 4s, false) && motion.opacity(3) == 1, "Reduced open hid rows");

    auto now = start;
    auto stage = std::make_shared<Stage>(app, false, [&] { return now; });
    ElementTree tree{std::make_shared<ui::PopupHost>(stage)};
    const auto frame = [&](Clock::duration elapsed, const wchar_t* file = nullptr) {
        now = start + elapsed;
        return render(app, tree, 780, 540, 96, preview ? file : nullptr, false, D2D1_POINT_2U{625, 100});
    };
    const auto scene = frame(0ms);
    check(stage->filter->open(), "Open filter during animation test");
    frame(10ms);
    frame(70ms);
    frame(190ms, L"Bridge.png");
    check(tree.key({VK_ESCAPE, true}) && !stage->filter->expanded(), "Cancel during menu takeoff");
    frame(195ms);
    frame(250ms, L"Closing.png");
    check(stage->filter->open(), "Reopen during close");
    frame(255ms);
    frame(360ms);
    frame(530ms);
    frame(600ms);
    frame(720ms, L"Rows.png");
    const auto open = frame(4s);
    if (!app.appearance().highContrast) {
        check(open != scene, "The open menu did not cover the scene");
    }
    check(tree.key({VK_DOWN, true}) && tree.key({VK_RETURN, true}) && stage->filter->selected() == 1,
          "Select after reopening");
    frame(4010ms);
    frame(4050ms, L"Fade.png");
    frame(4310ms, L"Return.png");
    stage->filter->set_selected(0);
    check(frame(6s) == scene, "Glass remained after the popup closed");
}

void keyboardMenu(Application& app) {
    auto stage = std::make_shared<Stage>(app, false);
    Viewer viewer{app, stage};
    auto& tree = viewer.elements();
    render(app, tree, 800, 540, 96);
    // Give the hidden window the keyboard cue used in the real message loop.
    SendMessageW(viewer.hwnd(), WM_KEYDOWN, VK_SHIFT, 0);
    SendMessageW(viewer.hwnd(), WM_KEYUP, VK_SHIFT, 0);
    check(viewer.focus_visible(), "Keyboard focus cue missing");
    for (unsigned key : {VK_ESCAPE, VK_RETURN, VK_TAB}) {
        check(tree.focus(stage->filter.get()), "Focus filter");
        check(tree.key({VK_F4, true}) && stage->filter->expanded(), "Keyboard open");
        render(app, tree, 800, 540, 96);
        check(!stage->moving(), "Keyboard open animated");
        tree.key({key, true});
        check(!stage->filter->expanded(), "Keyboard dismissal failed");
        if (key == VK_TAB) { check(!stage->filter->focused(), "Tab did not advance focus"); }
        render(app, tree, 800, 540, 96);
        check(!stage->moving(), "Keyboard close animated");
    }
}


void gallery(Application& app, bool preview) {
    auto stage = std::make_shared<Stage>(app, false);
    stage->still = true;
    ElementTree tree{std::make_shared<ui::PopupHost>(stage)};
    render(app, tree, 1000, 680, 96, preview ? L"Vista.png" : nullptr);
    check(stage->material() == glass::Material::hybrid, "Default glass");
    for (auto kind : {glass::Material::frosted, glass::Material::clear, glass::Material::liquid,
                      glass::Material::hybrid}) {
        stage->cycleMaterial();
        check(stage->material() == kind, "Cycle glass");
        const auto name = kind == glass::Material::clear ? L"Clear.png" :
                          kind == glass::Material::liquid ? L"Liquid.png" :
                          kind == glass::Material::frosted ? L"Frosted.png" : nullptr;
        render(app, tree, 1000, 680, 96, preview ? name : nullptr);
    }
    check(tree.pointer({.kind = PointerEvent::Kind::wheel, .position = {200, 200}, .wheelDelta = -1}), "Wheel");
    check(stage->destination() > 0, "No scroll");
    render(app, tree, 1000, 680, 96, preview ? L"Scroll.png" : nullptr);
    if (preview) {
        stage->navigate(-.31f);
        render(app, tree, 1000, 680, 96, L"Refraction.png");
    }
    stage->reset();
    check(tree.focus(stage->next.get()) && tree.key({VK_RETURN, true}), "Keyboard button");
    check(stage->destination() == 1, "Next");
    render(app, tree, 1000, 680, 96, preview ? L"Second.png" : nullptr);
    stage->previous->accessibility()->invoke();
    check(stage->destination() == 0, "Automation button");
    const auto b = stage->brightness->viewport_bounds();
    using Kind = PointerEvent::Kind;
    using Button = PointerEvent::Button;
    const float center = b.x + b.width * .65f;
    check(tree.pointer({Kind::down, {center, b.y + 20}, Button::left}), "Slider press");
    check(std::abs(stage->brightness->value() - 65) < .01, "Thumb and pointer coordinates differ");
    render(app, tree, 1000, 680, 96, preview ? L"Pressed.png" : nullptr);
    tree.pointer({Kind::move, {b.x + b.width + 35, b.y + 20}});
    check(stage->brightness->value() == 100, "Slider lost capture");
    tree.pointer({Kind::up, {b.x + b.width + 35, b.y + 20}, Button::left});
    check(tree.key({VK_HOME, true}) && stage->brightness->value() == 0, "Slider Home");
    check(tree.focus(stage->night.get()) && tree.key({VK_SPACE, true}) && tree.key({VK_SPACE, false}),
          "Toggle keys");
    check(stage->night->checked(), "Night mode");
    stage->brightness->set_value(75);
    render(app, tree, 1000, 680, 96, preview ? L"Night.png" : nullptr);
    stage->resetButton->accessibility()->invoke();
    check(!stage->night->checked(), "Night reset");
    check(stage->brightness->value() == 65, "Brightness reset");
    check(stage->filter->open(), "Open menu");
    render(app, tree, 1000, 680, 96, preview ? L"Menu.png" : nullptr);
    check(tree.key({VK_DOWN, true}) && tree.key({VK_ESCAPE, true}) && !stage->filter->expanded(), "Cancel filter");
    check(stage->filter->selected() == 0 && stage->filter->open(), "Cancel changed selection");
    check(tree.key({VK_DOWN, true}) && tree.key({VK_RETURN, true}), "Pick filter");
    check(stage->filter->selected() == 1, "Filter did not commit");
    render(app, tree, 1000, 680, 96);
    stage->filter->set_selected(3);
    render(app, tree, 1000, 680, 96, preview ? L"Noir.png" : nullptr);
    app.graphics().recreate();
    render(app, tree, 960, 880, 192, preview ? L"Dpi.png" : nullptr, true);
    check(!stage->moving(), "Reduced motion scheduled a frame");
    clippedFeedback(app, tree, *stage, *stage->brightness);

    auto buttons = std::make_shared<Stage>(app, false);
    buttons->still = true;
    ElementTree other{std::make_shared<ui::PopupHost>(buttons)};
    other.set_viewport({480, 440});
    other.update_layout();
    clippedFeedback(app, other, *buttons, *buttons->resetButton);
    Swell swell{};
    const auto start = Clock::now();
    check(swell.update(true, false, start, true), "Hover did not start");
    swell.update(true, false, start + std::chrono::milliseconds{100}, true);
    const auto growing = swell.expansion({48, 48});
    check(growing.x > growing.y && growing.y > 0, "Hover axes did not separate");
    swell.update(true, true, start + std::chrono::milliseconds{100}, true, {9, 2});
    check(swell.expansion({48, 48}).x == growing.x, "Press interrupted hover");
    swell.update(true, true, start + std::chrono::milliseconds{350}, true);
    check(swell.contact.x == 9 && swell.contact.y == 2, "Highlight moved after contact");
    check(swell.press.value > 1 && swell.expansion({48, 48}).y > 5.76f, "Missing or clipped press overshoot");
    swell.update(true, true, start + std::chrono::seconds{3}, true);
    const auto round = swell.expansion({48, 48});
    check(std::abs(round.x - 5.76f) < .001f && std::abs(round.y - round.x) < .001f, "Round press size");
    check(std::abs(swell.expansion({210, 48}).x - 9.84f) < .001f, "Wide press did not limit expansion");
    check(!swell.update(false, false, start + std::chrono::seconds{4}, false) &&
          swell.expansion({48, 48}).x == 0 && swell.expansion({48, 48}).y == 0, "Reduced motion did not reset hover");
    Spring spring{};
    const auto now = Clock::now();
    spring.step(now, true);
    const auto press = now + std::chrono::seconds{3};
    check(spring.to(1, press, true) && spring.value == 0, "Press skipped the transition after idle");
    check(spring.step(press + std::chrono::milliseconds{45}, true) && spring.value > 0 && spring.value < 1,
          "Spring");
    spring.target = 0;
    check(!spring.step(press + std::chrono::seconds{1}, true) && spring.value == 0, "Spring did not settle");
}
}

int main(int argc, char** argv) try {
    const auto command = argc > 1 ? std::string_view{argv[1]} : std::string_view{};
    Application app{command == "--warp"};
    auto device = app.graphics().d3d_device().query<IDXGIDevice>();
    wil::com_ptr<IDXGIAdapter> adapter;
    THROW_IF_FAILED(device->GetAdapter(adapter.put()));
    DXGI_ADAPTER_DESC desc{};
    THROW_IF_FAILED(adapter->GetDesc(&desc));
    std::wcout << desc.Description << L'\n';
    knobs();
    switchDrag(app, command == "--preview");
    menu(app, command == "--preview");
    keyboardMenu(app);
    gallery(app, command == "--preview");
    if (app.appearance().animations && !app.appearance().highContrast) {
        auto now = Clock::now();
        auto stage = std::make_shared<Stage>(app, false, [&] { return now; });
        ElementTree tree{std::make_shared<ui::PopupHost>(stage)};
        render(app, tree, 800, 540, 96);
        check(!stage->moving(), "Idle gallery requested a frame");
        const auto rect = stage->resetButton->viewport_bounds();
        const Point center{rect.x + 30, rect.y + 30};
        const D2D1_POINT_2U edge{UINT(rect.x) - 1, UINT(center.y)};
        const auto background = render(app, tree, 800, 540, 96, nullptr, false, edge);
        tree.pointer({PointerEvent::Kind::move, center});
        render(app, tree, 800, 540, 96);
        check(stage->moving(), "Hover did not schedule the next frame");
        tree.pointer({PointerEvent::Kind::down, center, PointerEvent::Button::left});
        render(app, tree, 800, 540, 96);
        now += std::chrono::milliseconds{235};
        const auto pressed = render(app, tree, 800, 540, 96, command == "--preview" ? L"Button.png" : nullptr,
                                    false, edge);
        check(pressed != background, "The press overshoot was clipped at the button bounds");
        check(stage->resetButton->viewport_bounds() == rect, "Visual press changed hit bounds");
        tree.pointer({PointerEvent::Kind::up, center, PointerEvent::Button::left});
        tree.pointer_leave();
        render(app, tree, 800, 540, 96);
        now += std::chrono::seconds{3};
        check(render(app, tree, 800, 540, 96, nullptr, false, edge) == background, "Released button did not return to its resting size");
    }
    {
        auto stage = std::make_shared<Stage>(app, true);
        Viewer viewer{app, stage};
        render(app, viewer.elements(), 800, 540, 96);
    }
    app.close();
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
