#pragma once
#include "world.hpp"

namespace frog {
// Equatorial directions relative to the mean equinox of J2000.
struct LunarPose {
    Vec3 center; // geocentric vector in metres
    Vec3 prime;  // outward normal at 0 degrees latitude and longitude
    Vec3 pole;
};
LunarPose lunarPose(double epoch);
Vec3 toJ2000(Vec3 equatorial, double epoch);
void placeSky(Frame& frame, double epoch, double sidereal, const Tangent& basis);
} // namespace frog
