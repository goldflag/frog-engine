#pragma once
#include "city_landmarks.hpp"

namespace frog::airside {
struct Airport {
    Geo reference;
    double angle; // degrees from north to the chart's negative Z axis
    Geo location(Vec3 p) const;
    Vec3 local(Geo at) const;
    bool replaces(Geo point) const;
};

inline constexpr Airport sfo{{37.616, -122.386, 2.6}, 27.9};
inline constexpr Airport haneda{{35.549, 139.782, 5.8}, -30.};
const Airport* nearby(Geo);
Float4 chart(Geo eye);
double grade(Geo at, double distance, double original);
std::span<const Sight> landmarks();
} // namespace frog::airside
