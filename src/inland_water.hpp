#pragma once
#include "city_stream.hpp"

namespace frog {
inline constexpr float noLake = -10000.f;
// Worker-side connectivity, then a small frame-side join with the current
// elevation pages. Index 0 in each row is a fast "any valid water" flag.
void prepareLakes(VectorTile&);
void resolveLakes(std::span<const CityEntry>, const Terrain&, WaterTable&, LakeColors* = nullptr);
Float4 reflectionPlane(std::span<const CityEntry>, const CityMap&, const Frame&);
double lakeGround(const VectorTile&, const LakeLevels&, double u, double v, double height);
} // namespace frog
