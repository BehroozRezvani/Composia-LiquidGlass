#include "Stage.hpp"
#include "Landscape.hpp"
#include <algorithm>
#include <cmath>
#include <winrt/Windows.UI.ViewManagement.h>

namespace vista {
namespace {
using Color = D2D1::ColorF;
using Box = D2D1_RECT_F;
using Ink = ID2D1Brush*;
constexpr float barWidth = 460;
constexpr float barHeight = 74;
constexpr float switchWidth = 66;

void place(Element& control, float x, float y, float width, float height) {
    control.set_preferred_size({width, height});
    control.set_offset({x, y});
}

unsigned indexOf(int page) {
    return static_cast<unsigned>((page % 3 + 3) % 3);
}

void label(ID2D1DeviceContext& dc, IDWriteFactory& factory, std::wstring_view text, Box bounds, float size,
           Ink brush, const wchar_t* family = L"Segoe UI",
           DWRITE_FONT_WEIGHT weight = DWRITE_FONT_WEIGHT_SEMI_BOLD) {
    wil::com_ptr<IDWriteTextFormat> format;
    THROW_IF_FAILED(factory.CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL,
                                             DWRITE_FONT_STRETCH_NORMAL, size, L"en-US", format.put()));
    THROW_IF_FAILED(format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER));
    THROW_IF_FAILED(format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER));
    THROW_IF_FAILED(format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP));
    dc.DrawText(text.data(), static_cast<UINT32>(text.size()), format.get(), bounds, brush,
                D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void symbol(ScopedSurfaceDraw& draw, wchar_t code, Point center, float size, Ink brush) {
    const auto [x, y] = center;
    label(*draw.context().get(), *draw.text_factory().get(), {&code, 1}, {x - size, y - size, x + size, y + size},
          size, brush, L"Segoe MDL2 Assets", DWRITE_FONT_WEIGHT_NORMAL);
}

bool effects() noexcept {
    try {
        return winrt::Windows::UI::ViewManagement::UISettings{}.AdvancedEffectsEnabled();
    } catch (...) { return false; }
}
}

// Adapted from liquid-glass controls/glass/physics.ts. See THIRD_PARTY_NOTICES.md.
bool Spring::step(Clock::time_point now, bool animate, float omega, float damping) {
    const float dt = std::max(0.f, std::chrono::duration<float>(now - last).count());
    last = now;
    if (!animate) {
        value = target;
        velocity = 0;
        return false;
    }
    return advance(dt, omega, damping);
}

bool Spring::advance(float dt, float omega, float damping) {
    const float x = value - target;
    if (damping >= .9995f) {
        const float b = velocity + omega * x, decay = std::exp(-omega * dt);
        value = target + (x + b * dt) * decay;
        velocity = (velocity - omega * b * dt) * decay;
    } else {
        const float rate = omega * damping;
        const float frequency = omega * std::sqrt(1 - damping * damping);
        const float c = std::cos(frequency * dt), s = std::sin(frequency * dt), decay = std::exp(-rate * dt);
        const float v = (velocity + rate * x) / frequency;
        value = target + decay * (x * c + v * s);
        velocity = decay * (frequency * (v * c - x * s) - rate * (x * c + v * s));
    }
    if (std::abs(value - target) < .0005f && std::abs(velocity) < .005f) {
        value = target;
        velocity = 0;
        return false;
    }
    return true;
}

bool Spring::to(float goal, Clock::time_point now, bool animate, float omega, float damping) {
    if (goal != target) {
        step(now, animate, omega, damping);
        target = goal;
    }
    return step(now, animate, omega, damping);
}

bool Swell::update(bool hover, bool down, Clock::time_point now, bool animate, Point at) {
    if (down && press.target == 0) { contact = at; }
    const float goal = hover || down ? 1.f : 0.f;
    const bool x = width.to(goal, now, animate, 17, .42f);
    const bool y = height.to(goal, now, animate, 12, .34f);
    const bool pressed = press.to(down ? 1.f : 0.f, now, animate);
    if (!down && !pressed) { contact = {}; }
    return x || y || pressed;
}

Point Swell::expansion(Size face) const {
    // Each side grows by 8% of the height on hover. Press adds up to
    // another 8% to the whole button, capped at six DIPs per side.
    const float grow = face.height * .08f;
    const float scale = std::min(.04f, 6 / std::max(1.f, face.width)) * std::clamp(press.value, -.12f, 1.15f);
    return {grow * width.value + face.width * scale, grow * height.value + face.height * scale};
}

Stage::Stage(Application& app, bool opaque, TimeSource clock)
    : Element({.kind = ElementLayout::Kind::canvas}), app_(app), clock_(std::move(clock)),
      glass_(app.graphics()), opaque_(opaque),
      timer_(app, [this] {
          const auto region = std::exchange(damage_, Rect{});
          invalidate(region);
      }) {
    makeFilter();
    settings();
    changed_ = app.on_appearance_changed([this](const Appearance&) { settings(); });
    observe_layout();
    resetButton = button(L"Reset view", [this] { reset(); }, 0xE72C);
    add(resetButton);

    dock_ = std::make_shared<Panel>([this](ScopedSurfaceDraw& draw, Size size) { toolbar(draw, size); },
                                    ElementLayout{.kind = ElementLayout::Kind::canvas});
    add(dock_);
    previous = button(L"Previous landscape", [this] { navigate(-1); }, 0xE76B);
    next = button(L"Next landscape", [this] { navigate(1); }, 0xE76C);
    dock_->add(previous);
    brightness = std::make_shared<ui::Slider>(L"Brightness", 0, 100, 65);
    brightness->set_tooltip(L"Brightness");
    // The slider maps its entire width to values. Paint the thumb in a
    // padded parent so it can extend beyond either end of the hit region.
    auto lane = std::make_shared<Panel>(
        [this, last = ui::State{}](ScopedSurfaceDraw& draw, Size) mutable {
            const auto state = brightness->state();
            if (state.focusVisible != last.focusVisible || state.pressed != last.pressed) {
                // Slider damage covers the hit region. The focus ring and thumb
                // also reach into the lane's two end caps.
                const auto laneBounds = brightness->parent()->viewport_bounds();
                const auto update = draw.update_bounds();
                if (update.left > laneBounds.x || update.right < laneBounds.x + laneBounds.width) {
                    request(laneBounds);
                }
                last = state;
            }
            track(draw, *brightness, state, exposure_, float(brightness->value() / 100));
        },
        ElementLayout{.padding = {22, 0, 22, 0}});
    lane->add(brightness);
    brightnessChanged_ = brightness->on_change([this](double) {
        dirty_ = true;
        invalidate();
    });
    dock_->add(lane);
    place(*lane, 104, 12, 183, 50);
    night = std::make_shared<ui::Toggle>(L"Night mode");
    night->set_drag_travel(switchWidth - 2 * Knob::inset);
    night->set_tooltip(L"Night mode");
    night->set_renderer([this](ScopedSurfaceDraw& draw, const ui::Control& c, ui::State state, const auto&) {
        track(draw, c, state, nightTrack_, night->checked() ? 1.f : 0.f);
    });
    nightChanged_ = night->on_change([this](bool checked) {
        dusk_.last = clock_();
        dusk_.target = checked ? 1.f : 0.f;
        invalidate();
    });
    dock_->add(night);
    place(*night, 316, 12, switchWidth, 50);
    dock_->add(next);
    place(*previous, 12, 12, 50, 50);
    place(*next, barWidth - 62, 12, 50, 50);
    traffic(0, L"Close", SC_CLOSE);
    traffic(1, L"Minimize", SC_MINIMIZE);
    traffic(2, L"Zoom", SC_MAXIMIZE);
}

void Stage::settings() {
    arrangeFilter();
    solid_ = opaque_ || app_.appearance().highContrast || !effects();
    dirty_ = true;
    invalidate();
}

void Stage::makeFilter() {
    filter = std::make_shared<ui::Dropdown>(L"Color filter",
                                            ui::Items::strings({L"Original", L"Amber", L"Glacial", L"Noir"}));
    filter->set_selected(0);
    filter->set_cursor(Cursor::hand);
    filter->set_tooltip(L"Color filter");
    filterChanged_ = filter->on_selection([this](ui::List::Index) {
        dirty_ = true;
        invalidate();
    });
    filter->set_renderer(
        [this](ScopedSurfaceDraw& draw, const ui::Control& c, ui::State s, const auto&) {
            const auto [x, y, w, h] = c.bounds();
            const auto& a = app_.appearance();
            const bool open = filter->expanded();
            const unsigned color = a.highContrast ? a.colors.buttonText : solid_ ? 0xffffff : 0x161c30;
            auto* ink = draw.solid_brush(color);
            auto* dc = draw.context().get();
            const float dy = (panel_.y >= c.viewport_bounds().y ? 6 : -6) * motion_.pull();
            for (auto offset : {Point{0, -4}, Point{-4, 3}, Point{4, 3}}) {
                dc->DrawEllipse({{31 + offset.x, h / 2 + offset.y + dy}, 5.5f, 5.5f}, ink, 1.45f);
            }
            label(*dc, *draw.text_factory().get(), filter->selected_text(), {44, 4 + dy, w - 38, h - 4 + dy},
                  15 * a.textScale, ink);
            symbol(draw, open ? 0xE70E : 0xE70D, {w - 28, h / 2 + dy}, 12, ink);
            focus(draw, {w, h}, s);
        });
    filter->set_row_renderer([this](ScopedSurfaceDraw& draw, std::size_t i, std::wstring_view text, Size size,
                                    ui::State s, const auto&) {
        // Remember only the last painted layout and visual state. The native
        // list can release focus and input immediately on dismissal.
        s.checked = filter->selected() == i;
        if (i < rows_.size()) {
            D2D1_MATRIX_3X2_F m;
            draw.context()->GetTransform(&m);
            rows_[i] = {{m._31 - origin_.x, m._32 - origin_.y, size.width, size.height}, s};
        }
        drawRow(draw, i, text, size, s);
    });
    add(filter);
}

void Stage::closingRows(ScopedSurfaceDraw& draw) {
    if (!motion_.visibility || !motion_.opacity(0)) { return; }
    auto* dc = draw.context().get();
    D2D1_MATRIX_3X2_F m;
    dc->GetTransform(&m);
    dc->PushAxisAlignedClip({list_.x, list_.y, list_.x + list_.width, list_.y + list_.height},
                            D2D1_ANTIALIAS_MODE_ALIASED);
    const auto restore = wil::scope_exit([&] {
        dc->SetTransform(m);
        dc->PopAxisAlignedClip();
    });
    const auto& items = filter->popup().items();
    for (std::size_t i = 0; i < std::min(rows_.size(), items.count); ++i) {
        const auto& [rect, state] = rows_[i];
        if (rect.width <= 0 || rect.height <= 0) { continue; }
        dc->SetTransform(D2D1::Matrix3x2F::Translation(rect.x, rect.y) * m);
        drawRow(draw, i, items.label(i), {rect.width, rect.height}, state);
    }
}

void Stage::drawRow(ScopedSurfaceDraw& draw, std::size_t i, std::wstring_view text, Size size, ui::State s) {
    const auto& a = app_.appearance();
    const float opacity = motion_.opacity(i);
    if (opacity == 0) { return; }
    const float w = size.width, h = size.height;
    auto* dc = draw.context().get();
    const bool active = s.selected || s.focused;
    const unsigned color = a.highContrast ? (active ? a.colors.highlightText : a.colors.buttonText)
                                          : (active || solid_ ? 0xffffff : 0x12182b);
    if (active || s.hovered) {
        dc->FillRoundedRectangle(
            {{1, 1, w - 1, h - 1}, 10, 10},
            draw.solid_brush(active ? (a.highContrast ? a.colors.highlight : 0x087dfa) : color,
                             opacity * (active ? 1.f : a.highContrast ? .22f : .10f)));
    }
    auto* ink = draw.solid_brush(color, opacity);
    if (s.checked) {
        symbol(draw, 0xE73E, {18, h / 2}, 13, ink);
    }
    label(*dc, *draw.text_factory().get(), text, {28, 0, w - 22, h}, 15 * a.textScale, ink);
}

void Stage::arrangeFilter() {
    const float scale = app_.appearance().textScale;
    filter->set_popup_presentation(
        {.minimumRowHeight = 36 * scale, .padding = 13, .paintHost = [this](ScopedSurfaceDraw& draw, Size size) {
             if (joining_) {
                 menuSlice(draw, panel_);
             } else {
                 plate(draw, menu_, {0, 0, size.width, size.height}, 18, .45f);
             }
         }});
    filter->set_preferred_size({82 + 76 * scale, std::max(60.f, 34 * scale)});
}

void Stage::picture(ID2D1DeviceContext& dc, ID2D1Bitmap1* art, float w, float h, float top) {
    const auto selected = filter->selected().value_or(0);
    const float fit = std::max(w / 1440, h / 960);
    if (!selected) {
        dc.DrawBitmap(art,
                      {w / 2 - 720 * fit, top + h / 2 - 480 * fit, w / 2 + 720 * fit, top + h / 2 + 480 * fit});
        return;
    }

    const D2D1::Matrix5x4F matrices[] = {
        {1.02f, .04f, .02f, 0, .08f, .93f, .02f, 0, .06f, .04f, .75f, 0, 0, 0, 0, 1, .015f, 0, 0, 0},
        {.69f, .06f, .05f, 0, .06f, .94f, .07f, 0, .05f, .10f, 1.f, 0, 0, 0, 0, 1, 0, .03f, .04f, 0},
        {.213f, .213f, .213f, 0, .715f, .715f, .715f, 0, .072f, .072f, .072f, 0, 0, 0, 0, 1, 0, 0, 0, 0}};
    wil::com_ptr<ID2D1Effect> matrix;
    THROW_IF_FAILED(dc.CreateEffect(CLSID_D2D1ColorMatrix, matrix.put()));
    THROW_IF_FAILED(matrix->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX,
                                     static_cast<const D2D1_MATRIX_5X4_F&>(matrices[selected - 1])));
    THROW_IF_FAILED(D2D1::SetDpiCompensatedEffectInput(&dc, matrix.get(), 0, art));
    dc.SetTransform(D2D1::Matrix3x2F::Scale(fit, fit) *
                    D2D1::Matrix3x2F::Translation(w / 2 - 720 * fit, top + h / 2 - 480 * fit));
    dc.DrawImage(matrix.get());
    dc.SetTransform(D2D1::Matrix3x2F::Identity());
}

void Stage::traffic(unsigned i, std::wstring name, unsigned command) {
    auto item = std::make_shared<ui::Button>(name, [this, command] {
        if (auto* window = host_window()) {
            const HWND hwnd = window->hwnd();
            const auto code = command == SC_MAXIMIZE && IsZoomed(hwnd) ? SC_RESTORE : command;
            PostMessageW(hwnd, WM_SYSCOMMAND, code, 0);
        }
    });
    item->set_tooltip(name);
    item->set_renderer([this, i](ScopedSurfaceDraw& draw, const ui::Control&, ui::State state, const auto&) {
        const auto& a = app_.appearance();
        constexpr unsigned colors[]{0xff6059, 0xffbd44, 0x28c840};
        const D2D1_ELLIPSE dot{{11, 13}, 6.5f, 6.5f};
        auto* dc = draw.context().get();
        dc->FillEllipse(dot, draw.solid_brush(a.highContrast ? a.colors.buttonFace : colors[i]));
        dc->DrawEllipse(
            dot, draw.solid_brush(a.highContrast ? a.colors.buttonText : 0x000000, a.highContrast ? 1.f : .18f));
        if (state.hovered || state.focusVisible || a.highContrast) {
            constexpr wchar_t signs[]{0xE711, 0xE738, 0xE740};
            symbol(draw, signs[i], {11, 13}, 8, draw.solid_brush(a.highContrast ? a.colors.buttonText : 0x26140b));
        }
        if (state.focusVisible) {
            dc->DrawEllipse({{11, 13}, 9, 9}, draw.solid_brush(a.colors.highlight), 2);
        }
    });
    place(*item, 13 + 22.f * i, 14, 22, 26);
    add(item);
}

void Stage::on_layout_updated() {
    const auto [x, y, w, h] = bounds();
    place(*filter, w - 76 - (82 + 76 * app_.appearance().textScale), 12, 82 + 76 * app_.appearance().textScale,
          std::max(60.f, 34 * app_.appearance().textScale));
    place(*resetButton, w - 76, 12, 60, 60);
    place(*dock_, (w - barWidth) / 2, h - 100, barWidth, barHeight);
}

void Stage::point(Point position) {
    const auto old = pointer_;
    pointer_ = position;
    if (filter->expanded() && (panel_.contains(old.x, old.y) || panel_.contains(position.x, position.y))) {
        invalidate(panel_);
    }
    for (auto* item : {static_cast<Element*>(dock_.get()), static_cast<Element*>(resetButton.get()),
                       static_cast<Element*>(filter.get())}) {
        const auto r = item->bounds();
        if (r.contains(position.x, position.y) || r.contains(old.x, old.y)) {
            if (item == dock_.get()) { item->invalidate(); }
            else { invalidate(buttonBounds(r)); }
        }
    }
}

void Stage::navigate(float pages) {
    if (scroll_.value == scroll_.target) {
        scroll_.last = clock_();
    }
    scroll_.target += pages;
    dirty_ = true;
    invalidate();
}

void Stage::reset() {
    filter->set_selected(0);
    night->set_checked(false);
    brightness->set_value(65);
    navigate(-scroll_.target);
}

bool Stage::on_pointer(const PointerEvent& e) {
    if (e.kind != PointerEvent::Kind::wheel) {
        return false;
    }
    navigate(-e.wheelDelta * (e.wheelPages ? 1 : .18f));
    return true;
}

void Stage::cycleMaterial() {
    switch (material_) {
    case glass::Material::hybrid: material_ = glass::Material::frosted; break;
    case glass::Material::frosted: material_ = glass::Material::clear; break;
    case glass::Material::clear: material_ = glass::Material::liquid; break;
    case glass::Material::thumb:
    case glass::Material::liquid: material_ = glass::Material::hybrid; break;
    }
    invalidate();
}

bool Stage::on_key(const KeyEvent& e) {
    if (!e.down || e.alt || e.control) {
        return false;
    }
    if (e.key == VK_NEXT || e.key == VK_PRIOR) {
        navigate(e.key == VK_NEXT ? 1.f : -1.f);
        return true;
    }
    return false;
}

void Stage::request(Rect r) {
    if (timer_.running()) {
        const float x = std::min(damage_.x, r.x), y = std::min(damage_.y, r.y);
        damage_ = {x, y, std::max(damage_.x + damage_.width, r.x + r.width) - x,
                   std::max(damage_.y + damage_.height, r.y + r.height) - y};
    } else {
        damage_ = r;
        timer_.start(std::chrono::milliseconds{16});
    }
}

void Stage::backdrop(Size size, float scale) {
    auto& graphics = app_.graphics();
    if (generation_ != graphics.generation()) {
        generation_ = graphics.generation();
        prints_ = {};
        dirty_ = true;
    }
    const auto& a = app_.appearance();
    const float w = size.width, h = size.height;
    if (!dirty_ && w == view_.width && h == view_.height && scale == scale_) {
        return;
    }
    const int base = static_cast<int>(std::floor(scroll_.value));
    const float offset = std::round((scroll_.value - base) * h * scale) / scale;
    if (!a.highContrast) {
        for (int i = base; i <= base + (offset > 0); ++i) {
            auto& art = prints_[indexOf(i)];
            if (!art.bitmap()) {
                glass_.paint(art, {1440, 960}, 1, [&](auto& dc) { landscape(dc, indexOf(i)); }, false);
            }
        }
    }
    glass_.paint(scene_, size, scale, [&](ID2D1DeviceContext& dc) {
        dc.Clear(Color(a.highContrast ? a.colors.window : 0x18203b));
        wil::com_ptr<ID2D1SolidColorBrush> ink;
        THROW_IF_FAILED(
            dc.CreateSolidColorBrush(Color(a.highContrast ? a.colors.windowText : 0xffffff), ink.put()));
        for (int i = 0; i <= int(offset > 0); ++i) {
            const auto page = indexOf(base + i);
            const float top = h * i - offset;
            dc.PushAxisAlignedClip({0, top, w, top + h}, D2D1_ANTIALIAS_MODE_ALIASED);
            const auto end = wil::scope_exit([&] { dc.PopAxisAlignedClip(); });
            if (!a.highContrast) {
                picture(dc, prints_[page].bitmap(), w, h, top);
                const float twilight = std::clamp(dusk_.value, 0.f, 1.f);
                if (twilight > 0) {
                    ink->SetColor(Color(0x060e3f, .73f * twilight));
                    dc.FillRectangle({0, top, w, top + h}, ink.get());
                    ink->SetColor(Color(0xe7f1ff, .74f * twilight));
                    for (int star = 1; star <= 144; ++star) {
                        const float radius = .5f + .14f * (star % 6);
                        dc.FillEllipse(
                            {{w * ((star * 1531) % 2197) / 2197, top + h * ((star * star * 731) % 1471) / 5200},
                             radius,
                             radius},
                            ink.get());
                    }
                    ink->SetColor(Color(0xffffff));
                }
                const float delta = static_cast<float>(brightness->value()) - 65;
                if (delta != 0) {
                    ink->SetColor(delta < 0 ? Color(0x060a20, -delta * .011f) : Color(0xfff6eb, delta * .009f));
                    dc.FillRectangle({0, top, w, top + h}, ink.get());
                    ink->SetColor(Color(0xffffff));
                }
            }
            constexpr const wchar_t* places[]{L"Moraine Lake", L"Lake Bled", L"Loch Lomond"};
            constexpr const wchar_t* countries[]{L"C A N A D A", L"S L O V E N I A", L"S C O T L A N D"};
            const float title = std::min({w * .087f, h * .081f, 60.f * a.textScale});
            const float y = top + h - 120.f;
            auto& factory = *graphics.text_factory().get();
            label(dc, factory, countries[page], {0, y - title * 1.48f - 14, w, y - title * 1.48f + 14},
                  std::min(title * .27f, 13 * a.textScale), ink.get());
            label(dc, factory, places[page], {0, y - title * 1.32f, w, y + title * .11f}, title, ink.get(),
                  L"Segoe UI", DWRITE_FONT_WEIGHT_BOLD);
        }
    });
    dirty_ = false;
    view_ = size;
    scale_ = scale;
    ++serial_;
}

void Stage::paint(ScopedSurfaceDraw& draw) {
    auto* dc = draw.context().get();
    D2D1_MATRIX_3X2_F m;
    dc->GetTransform(&m);
    origin_ = {m._31, m._32};
    float dpi, unused;
    dc->GetDpi(&dpi, &unused);
    now_ = clock_();
    const auto& a = app_.appearance();
    animate_ = !still && a.animations && !a.highContrast;
    const auto b = bounds();
    if (b.width <= 0 || b.height <= 0) {
        return;
    }
    // A hover repaint can arrive between full animation frames. Keep the
    // backdrop in sync with the undamaged part of the same surface.
    const auto update = draw.update_bounds();
    if (update.left <= 0 && update.top <= 0 && update.right >= b.width - .01f && update.bottom >= b.height - .01f) {
        const float old = scroll_.value;
        if (scroll_.step(now_, animate_, 18.5f, .758f)) {
            request({0, 0, b.width, b.height});
        } else {
            scroll_.value = scroll_.target = std::fmod(scroll_.target, 3.f);
        }
        dirty_ |= old != scroll_.value;
        const float nightBefore = dusk_.value;
        if (dusk_.step(now_, animate_, 22.4f, .758f)) {
            request({0, 0, b.width, b.height});
        }
        dirty_ |= nightBefore != dusk_.value;
    }
    backdrop({b.width, b.height}, dpi / 96);
    dc->DrawBitmap(scene_.bitmap());
    updateMenu(draw);
    if (!joining_) {
        const auto r = filter->viewport_bounds();
        plate(draw, trigger_, r, r.height / 2, .38f, &filterSwell_);
    }
    updateButton(draw, *resetButton, resetSwell_, true);
    const auto reset = resetButton->viewport_bounds();
    plate(draw, resetTile_, reset, reset.height / 2, .32f, &resetSwell_);
}

Point Stage::contact(Rect r, ui::State s) const {
    if (s.focusVisible || !r.contains(pointer_.x, pointer_.y)) { return {}; }
    return {pointer_.x - r.x - r.width / 2, pointer_.y - r.y - r.height / 2};
}

// Reserve the full excursion in the scene. The native buttons keep their
// original layout, hit regions and focus rings while the glass grows past them.
Rect Stage::buttonBounds(Rect r) {
    return {r.x - 12, r.y - 12, r.width + 24, r.height + 24};
}

void Stage::updateButton(ScopedSurfaceDraw& draw, const ui::Control& c, Swell& swell, bool active) {
    const auto bounds = c.viewport_bounds();
    const auto state = c.state();
    const auto before = swell.expansion({bounds.width - 12, bounds.height - 12});
    const bool moving = swell.update(active && state.hovered, active && state.pressed, now_, animate_,
                                     contact(bounds, state));
    const auto after = swell.expansion({bounds.width - 12, bounds.height - 12});
    const auto area = buttonBounds(bounds);
    const auto clip = draw.update_bounds();
    const bool clipped = clip.left > area.x || clip.top > area.y || clip.right < area.x + area.width ||
                         clip.bottom < area.y + area.height;
    if (moving || (clipped && (before.x != after.x || before.y != after.y))) { request(area); }
}

void Stage::plate(ScopedSurfaceDraw& draw, Tile& tile, Rect bounds, float radius, float tint, const Swell* swell) {
    auto* dc = draw.context().get();
    const auto& a = app_.appearance();
    const auto [left, top, w, h] = bounds;
    const auto grow = swell ? swell->expansion({w - 12, h - 12}) : Point{};
    const float inset = 6 - grow.y;
    if (solid_) {
        const float dx = 6 - grow.x;
        const D2D1_ROUNDED_RECT r{{left + dx, top + inset, left + w - dx, top + h - inset}, radius, radius};
        dc->FillRoundedRectangle(r, draw.solid_brush(a.highContrast ? a.colors.buttonFace : 0x323443));
        dc->DrawRoundedRectangle(r, draw.solid_brush(a.highContrast ? a.colors.buttonText : 0x6c7083));
        return;
    }
    D2D1_MATRIX_3X2_F m;
    dc->GetTransform(&m);
    const float x = m._31 - origin_.x, y = m._32 - origin_.y;
    const auto r = swell ? buttonBounds(bounds) : bounds;
    glass::Lens spec{{x + r.x, y + r.y, r.width, r.height}, radius + grow.y, inset + top - r.y};
    if (swell) {
        spec.pressure = swell->press.value;
        spec.contactX = swell->contact.x;
        spec.contactY = swell->contact.y;
    }
    spec.tint = tint;
    spec.widening = grow.x - grow.y;
    illuminate(spec, {x + left, y + top, w, h});
    renderTile(tile, spec);
    // The allocation rounds up to device pixels at fractional DPI. Draw
    // at its native size so the rim and the track sample the same texels.
    const auto size = tile.layer.bitmap()->GetSize();
    dc->DrawBitmap(tile.layer.bitmap(), {r.x, r.y, r.x + size.width, r.y + size.height});
}

Point Stage::light(Rect bounds) const {
    const auto [x, y, w, h] = bounds;
    const float dx = (pointer_.x - x - w * .5f) / (w * .5f);
    const float dy = (pointer_.y - y - h * .5f) / (h * .5f);
    const bool follows = material_ == glass::Material::liquid || material_ == glass::Material::hybrid;
    return follows && std::abs(dx) <= 1 && std::abs(dy) <= 1 ? Point{dx, dy} : Point{};
}

void Stage::illuminate(glass::Lens& spec, Rect bounds) const {
    const auto [dx, dy] = light(bounds);
    spec.lightX = dx;
    spec.lightY = dy;
    spec.material = material_;
    if (material_ == glass::Material::liquid) {
        spec.tint = spec.tint < 0 ? -.6f : .6f;
        spec.join.tint = spec.tint;
    }
    spec.lightMix = std::min(1.f, std::hypot(dx, dy) * 3);
}

void Stage::renderTile(Tile& tile, const glass::Lens& spec) {
    if (tile.serial != serial_ || !(spec == tile.shape)) {
        glass_.refract(tile.layer, scene_, spec);
        tile.serial = serial_;
        tile.shape = spec;
        ++tile.revision;
    }
}

void Stage::focus(ScopedSurfaceDraw& draw, Size size, ui::State s) {
    if (!s.focusVisible) {
        return;
    }
    const D2D1_ROUNDED_RECT r{{3, 3, size.width - 3, size.height - 3}, size.height / 2, size.height / 2};
    auto* dc = draw.context().get();
    const auto& a = app_.appearance();
    if (!a.highContrast) {
        dc->DrawRoundedRectangle(r, draw.solid_brush(0x133151), 4);
    }
    dc->DrawRoundedRectangle(r, draw.solid_brush(a.highContrast ? a.colors.highlight : 0xffffff), 2);
}

std::shared_ptr<ui::Button> Stage::button(std::wstring name, std::function<void()> action, wchar_t icon) {
    auto button = std::make_shared<ui::Button>(name, std::move(action));
    button->set_tooltip(name);
    button->set_cursor(Cursor::hand);
    button->set_renderer([this, icon, local = Swell{}](ScopedSurfaceDraw& draw, const ui::Control& c,
                                                       ui::State s, const auto&) mutable {
        const auto [x, y, w, h] = c.bounds();
        const bool standalone = &c == resetButton.get();
        auto& swell = standalone ? resetSwell_ : local;
        if (!standalone && swell.update(s.hovered, s.pressed, now_, animate_, contact(c.viewport_bounds(), s))) {
            request(c.viewport_bounds());
        }
        const auto& a = app_.appearance();
        const auto grow = swell.expansion({38, 38});
        unsigned color = a.highContrast ? a.colors.buttonText : 0xffffff;
        if (standalone) {
            if (!solid_) {
                color = 0x182038;
            }
        } else if (grow.x > 0 || grow.y > 0) {
            auto* dc = draw.context().get();
            dc->FillEllipse({{w / 2, h / 2}, 19 + std::min(grow.x, 6.f), 19 + std::min(grow.y, 6.f)},
                            draw.solid_brush(a.highContrast ? a.colors.highlight : 0xffffff,
                                             a.highContrast ? 1 : std::clamp(.065f * grow.x, 0.f, 1.f)));
            if (a.highContrast) {
                color = a.colors.highlightText;
            }
        }
        const float scale = 1 + .04f * (swell.width.value + swell.press.value);
        symbol(draw, icon, {w / 2, h / 2}, (standalone ? 20 : 18) * scale, draw.solid_brush(color));
        focus(draw, {w, h}, s);
    });
    return button;
}

void Stage::toolbar(ScopedSurfaceDraw& draw, Size size) {
    plate(draw, bar_, {0, 0, size.width, size.height}, size.height / 2, -.64f);
    auto* dc = draw.context().get();
    const auto& a = app_.appearance();
    const unsigned color = a.highContrast ? a.colors.buttonText : 0xffffff;
    for (float x : {68.f, barWidth - 68}) {
        dc->FillRectangle({x, 24, x + 1, 50}, draw.solid_brush(color, a.highContrast ? 1.f : .34f));
    }
    symbol(draw, 0xE708, {301, 37}, 18, draw.solid_brush(color));
    symbol(draw, 0xE706, {94, 37}, 20, draw.solid_brush(color));
}

Viewer::Viewer(Application& app, const std::shared_ptr<Stage>& stage)
    : ElementWindow(
          app, L"Vista", 1000, 680, std::make_shared<ui::PopupHost>(stage),
          Options{.style = {}, .frame = Frame::resizable_borderless, .corners = Corners::round, .shadow = true}),
      stage_(stage) {
    shortcuts_ = on_key_preview([this](const KeyEvent& e) {
        if (e.key != 'M' || !e.down || e.alt || e.control) { return false; }
        if (!(e.keyData & (1 << 30))) { stage_->cycleMaterial(); }
        return true;
    });
    set_frame_hit_test([this](Point p) -> LRESULT {
        return p.y < 64 && elements().hit_test(p) == stage_.get() ? HTCAPTION : HTCLIENT;
    });
}

std::optional<LRESULT> Viewer::on_message(UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_GETMINMAXINFO) {
        auto& min = reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize;
        min = {static_cast<LONG>(480 * scale()), static_cast<LONG>(440 * scale())};
        return 0;
    }
    if (msg == WM_SETTINGCHANGE) {
        stage_->settings();
    }
    if (msg == WM_MOUSEMOVE || msg == WM_LBUTTONDOWN) {
        stage_->point(pointer_position(lp));
    }
    if (msg == WM_MOUSELEAVE) {
        stage_->point({-500, -500});
    }
    return ElementWindow::on_message(msg, wp, lp);
}
} // namespace vista
