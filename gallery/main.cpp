#include "Stage.hpp"

namespace vista {
int controls_gallery(composia::Application&, int show, bool smoke);
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int show) try {
    bool controls{}, warp{}, opaque{}, smoke{};
    std::wstring_view rest{args};
    while (!rest.empty()) {
        const auto end = rest.find_first_of(L" \t");
        const auto option = rest.substr(0, end);
        controls |= option == L"--controls";
        warp |= option == L"--warp";
        opaque |= option == L"--opaque";
        smoke |= option == L"--smoke";
        if (end == rest.npos) { break; }
        rest.remove_prefix(end + 1);
    }
    composia::Application app{warp};
    int result{};
    if (controls) {
        result = vista::controls_gallery(app, show, smoke);
    } else {
        auto stage = std::make_shared<vista::Stage>(app, opaque);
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
