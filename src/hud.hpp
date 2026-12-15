#pragma once

#include <cstdint>
#include <vector>
#include <string_view>

namespace frog {
struct Flight;
struct Explorer;
struct Place;

// Pixel coordinates from the upper left. RGB is linear, alpha is straight.
struct HudVertex {
    float x, y, u, v, r, g, b, a;
};

inline constexpr int hudCapacity = 32768;
inline constexpr int hudAtlasWidth = 1024;
inline constexpr int hudAtlasHeight = 512;

struct HudStats {
    std::uint32_t width{}, height{};
    double latitude{}, longitude{};               // geographic degrees
    double altitudeM{}, speedMps{}, headingDeg{}; // MSL, camera speed, clockwise from north
    double fps{}, cpuMs{}, gpuMs{-1};             // non-positive readings display as unavailable
    std::uint64_t triangles{};
    double memoryMiB{}; // renderer allocations
    bool autoplay{}, paused{};
    double tourSeconds{};
    bool creditsOnly{}, swiss{}, bay{}, forest{}, orbit{}, walking{};
    std::string_view target;
    double targetM{};
    bool globe{}, streaming{}, online{};
    int view{}, debug{}, resident{}, wanted{}, matched{}, zoom{}, queued{};
    int photoZoom{}, elevationZoom{};
    bool surveysWanted{};
    double localHour{}; // local solar time
    int uploads{};
    std::uint64_t failures{};
    bool clouds{true};
    std::string_view weather{}, station{};
    bool nightRoads{}, radiance{}, oceanColour{}, coastalSurvey{}, opticalDepth{};
    bool usSurvey{}, nycSurvey{};
    unsigned vectorTiles{}, buildings{}, trees{};
    bool traveling{};
    const Place* destination{};
};

// Draw with a triangle list, SRC_ALPHA / ONE_MINUS_SRC_ALPHA, and data/hud.r8
// as a linearly filtered R8_UNORM atlas on binding 3. All geometry is in pixels.
std::vector<HudVertex> makeHud(const HudStats& stats, Explorer&, const Flight&);

} // namespace frog
