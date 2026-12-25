#include "Stage.hpp"

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int show) try {
    const std::wstring_view option{args};
    composia::Application app{option == L"--warp"};
    int result{};
    {
        auto stage = std::make_shared<vista::Stage>(app, option == L"--opaque");
        vista::Viewer window{app, stage};
        window.show(show);
        result = app.run();
    }
    app.close();
    return result;
} catch (...) {
    LOG_CAUGHT_EXCEPTION();
    return 1;
}
