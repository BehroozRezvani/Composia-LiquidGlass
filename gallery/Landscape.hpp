#pragma once

#include <composia/Native.hpp>
#include <d2d1_3.h>

namespace vista {
// Original illustrations in a fixed 1440 by 960 coordinate space.
void landscape(ID2D1DeviceContext& canvas, unsigned scene);
}
