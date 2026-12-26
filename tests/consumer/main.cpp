#include <composia/LiquidGlass.hpp>

int main() {
    composia::controls::Button button{L"Save", [] {}};
    const composia::liquidglass::Theme theme{composia::Appearance{.dark = true}};
    theme.apply(button, composia::liquidglass::ButtonStyle::accent);
    return button.tokens() == theme.tokens() ? 0 : 1;
}
