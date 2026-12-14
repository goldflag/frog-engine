#pragma once
#include "mesh_builder.hpp"

namespace frog {
inline constexpr size_t maxSights = 128;
struct Sight {
    std::string_view name, city;
    Geo at;             // lat/lon. alt is the nominal height of the landmark above its base.
    double east, south; // half extents of the exclusion rectangle in the model frame
    double angle;       // clockwise degrees from north
    double minHeight;   // replace only structures this tall within the exclusion
    void (*build)(architecture::Builder&);
    bool crossing{}; // place on water and replace generated bridge segments
    std::optional<Geo> lake{}; // water-level anchor for a structure on an inland shore
    double apron{}; // nonzero for airside groups on a common graded platform
};

// The builder is already oriented around the landmark's centre. Emit geometry
// in metres relative to the base, with y upward. One mesh per named landmark.
std::span<const Sight> cityLandmarks();
std::span<const Sight> manhattanLandmarks();
std::span<const Sight> europeanLandmarks();
std::span<const Sight> pacificLandmarks();
std::span<const Sight> riverCrossings();
Landmark makeLandmark(const Sight&);
} // namespace frog
