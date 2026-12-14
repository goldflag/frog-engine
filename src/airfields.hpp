#pragma once
#include "world.hpp"
#include <filesystem>

namespace frog {
constexpr uint32_t runwayCount = 32;
constexpr uint32_t maxAirfieldLights = runwayCount * 1200;
// Binding 12 in pages.glsl. The nearest 32 strips fit in a per-cell
// bit mask. Positions are relative to the eye's geographic coordinates.
struct Runway {
    Float4 track;   // offset east, south and direction of increasing chainage
    Float4 section; // half length, half width, centre elevation and slope
    Float4 marking; // threshold displacements, metres/radian east and packed identifiers
};
struct RunwayTable {
    std::array<uint32_t,4> control{};
    std::array<uint32_t,256> cells{};
    std::array<Runway,runwayCount> strips{};
};
static_assert(sizeof(RunwayTable)==16*(65+3*runwayCount));

class Airfields {
    struct Strip {
        Geo centre{};
        Runway layout{};
    };
    std::vector<Strip> records;
    auto start(double latitude) const;
  public:
    bool load(const std::filesystem::path& path);
    size_t size() const { return records.size(); }
    RunwayTable view(Geo eye) const;
    double height(Geo at, double distance, double original) const;
};
uint32_t airfieldLights(const RunwayTable&,std::span<Float4> output);
} // namespace frog
