#pragma once
#include "traffic.hpp"

namespace frog {
// Metres on the Bay chart, with the waterline at zero and the bow facing
// local -Z. Model indices returned by sail() are relative to this fleet.
std::vector<Landmark> watercraft();
std::vector<Vehicle> sail(double seconds);
} // namespace frog
