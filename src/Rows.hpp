#pragma once

#include <composia/LiquidGlass.hpp>
#include <composia/List.hpp>

namespace composia::liquidglass::detail {

bool auto_hide_scrollbars() noexcept;

controls::List::RowRenderer rows(const controls::List&, const Theme&, controls::List* view = nullptr);
}
