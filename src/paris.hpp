#pragma once
#include "city_landmarks.hpp"

namespace frog {
struct VectorTile;
void fitParisCourts(VectorTile&);
std::span<const Sight> parisLandmarks();
} // namespace frog
