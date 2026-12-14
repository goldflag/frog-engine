#pragma once
#include "city_landmarks.hpp"

namespace frog {
std::span<const Sight> tokyoLandmarks();
struct TokyoDisplay {
    size_t landmark;
    Vec3 point, face;
    float width, power, palette;
    bool lantern{};
};
std::span<const TokyoDisplay> tokyoDisplays();
} // namespace frog
