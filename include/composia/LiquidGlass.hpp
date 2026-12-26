#pragma once

#include <composia/Control.hpp>

namespace composia {
class Text;
}

namespace composia::controls {
class List;
class Picker;
class ContextMenu;
class AutoSuggest;
class Progress;
}

namespace composia::liquidglass {
namespace detail { class Backdrop; }

enum class Material { hybrid, frosted, clear, liquid, opaque };
enum class ButtonStyle { glass, accent, plain };
enum class ToggleStyle { checkBox, toggleSwitch, switchOnly };
enum class ProgressStyle { bar, ring };
enum class TextStyle { body, label, title, headline };

struct Palette {
    std::uint32_t window, text, secondary, separator, track, selection, selectionText, menu;
};

// A snapshot of the UI thread's appearance. Renderers retain what they need.
// High contrast always uses opaque system colors. Construct again when
// Windows changes AdvancedEffectsEnabled or the application's appearance.
class Theme {
public:
    explicit Theme(const Appearance& = Appearance::current(), Material = Material::hybrid);
    [[nodiscard]] const Palette& colors() const noexcept { return colors_; }
    [[nodiscard]] const controls::StyleTokens& tokens() const noexcept { return tokens_; }
    [[nodiscard]] bool transparent() const noexcept { return bool(backdrop_); }
    [[nodiscard]] bool dark() const noexcept { return dark_; }
    [[nodiscard]] bool high_contrast() const noexcept { return contrast_; }
    [[nodiscard]] bool animations() const noexcept { return animations_; }

    // Install the window's damage expander and style the current tree. Apply
    // variants and style newly inserted elements with this same theme, so
    // the window also tracks their backdrop dependencies.
    void apply(ElementWindow&) const;
    void apply_tree(Element&) const;
    void apply(controls::Button&, ButtonStyle = ButtonStyle::glass) const;
    void apply(controls::Toggle&, ToggleStyle = ToggleStyle::checkBox) const;
    void apply(controls::RadioGroup&) const;
    void apply(controls::Slider&) const;
    void apply(controls::Splitter&) const;
    void apply(controls::Progress&, ProgressStyle = ProgressStyle::bar) const;
    void apply(TextBox&) const;
    void apply(controls::ScrollView&) const;
    void apply(controls::List&) const;
    void apply(controls::Picker&) const;
    void apply(controls::ContextMenu&) const;
    void apply(controls::AutoSuggest&) const;
    void apply(Text&, TextStyle = TextStyle::body) const;
private:
    Palette colors_;
    controls::StyleTokens tokens_;
    bool dark_, contrast_, animations_;
    std::shared_ptr<detail::Backdrop> backdrop_;
};

} // namespace composia::liquidglass
