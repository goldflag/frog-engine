#pragma once
#include "city_landmarks.hpp"

namespace frog {
struct VectorTile;
struct WalkRoute;
std::vector<WalkRoute> centralParkRoutes(const VectorTile&);
std::span<const Sight> centralParkLandmarks();
void fitCentralPark(VectorTile&);
bool centralParkMasonry(Geo);
struct ParkWalk {
    Geo lake;
    double height; // surface in metres above the water
};
std::optional<ParkWalk> centralParkWalk(Geo);
} // namespace frog
