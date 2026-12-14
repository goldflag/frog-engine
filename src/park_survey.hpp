#pragma once
#include "vector_tile.hpp"

namespace frog {
// Optional FCP1/FCP2 survey. Loaded once by each tile reader, then shared
// read-only by that reader's workers. No extra GPU state or cache format.
class ParkSurvey {
    std::vector<uint16_t> terrain;
    struct Crown {
        uint16_t x, z, profile;
    };
    std::vector<Crown> crowns;

  public:
    static bool contains(Geo);
    bool load(const std::filesystem::path&, bool vectors);
    void apply(TilePixels&) const;
    void apply(VectorTile&) const;
};
} // namespace frog
