#pragma once

#include "facade_details.hpp"
#include "traffic.hpp"

namespace frog {
struct StreetLight {
    Float4 sphere; // position in the active chart and influence radius
    Float4 color;  // linear RGB, width of emitter
    Float4 beam;   // facing direction XZ, kind, sign palette
};

struct StreetLightGrid {
    static constexpr unsigned side = 32, capacity = 512, perCell = 8;
    Float4 bounds; // XZ origin, inverse cell width, enabled
    std::array<std::array<uint32_t,perCell>, side*side> cells; // nearest contributors, one-based
    std::array<StreetLight,capacity> lamps;
};
static_assert(sizeof(StreetLightGrid) == 16+32*32*32+512*48);

// Extract the actual lamp centres from the models once. Build a small light
// list around the viewer for nearby glass, bodywork and wet ground only.
class StreetLighting {
    struct Mount {
        float x,y,z;
        int type;
        Float4 color;
    };
    std::vector<std::vector<Mount>> mounts;
    std::array<std::array<float,StreetLightGrid::perCell>,StreetLightGrid::side*StreetLightGrid::side> ranks;
  public:
    void addModel(const Landmark&, bool motor);
    void sample(StreetLightGrid&, const Frame&, const CityMap&, Terrain, std::span<const Vehicle>,
                std::span<const FacadePart>);
};
} // namespace frog
