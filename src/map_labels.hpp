#pragma once
#include "places.hpp"
#include <array>
#include <span>

namespace frog {
struct MapLabel {
    const Place* place; // Stable across searches for the lifetime of the Places index.
    float x, y;         // Surface anchor in logical pixels, origin at top left.
    bool landmark;
};

class MapLabels {
    std::array<MapLabel, 24> visible{};

  public:
    // Highest priority first. The returned span is valid until the next projection.
    std::span<const MapLabel> project(Places&, const Camera&, Terrain, float width, float height);
};
} // namespace frog
