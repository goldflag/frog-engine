#pragma once
#include "traffic.hpp"
#include "rivers.hpp"

namespace frog {

// Bow faces -Z, model waterline at Y = 0. Append nearby traffic with X/Z
// in metres east and south of eye, Y above sea level and model in riverFleet().
std::vector<Landmark> riverFleet();
void sailRivers(Geo eye, double seconds, std::vector<Vehicle>& out);
} // namespace frog
