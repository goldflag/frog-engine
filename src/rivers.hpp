#pragma once
#include "world.hpp"

namespace frog {
inline constexpr double seineLevel = 28.5; // metres MSL in central Paris
// Only level a water polygon in the central reaches covered by a chart.
// The Seine is elevated. The other three charts meet a tidal estuary.
// Sediment is an appearance estimate, independent of aerial photo seams.
inline Float4 riverDatum(Geo eye) {
    auto near = [&](double lat, double lon) {
        return std::abs(eye.lat-lat) < .09 && std::abs(eye.lon-lon) < .14;
    };
    if (near(48.857, 2.325))
        return {float(seineLevel), 1, .56f, 3.2f};
    if (near(51.50, -.095))
        return {0, 1, .93f, 4.6f};
    if (near(40.72, -74.))
        return {0, 1, .29f, 2.2f};
    if (near(35.669, 139.775))
        return {0, 1, .14f, 2.4f};
    return {};
}
} // namespace frog
