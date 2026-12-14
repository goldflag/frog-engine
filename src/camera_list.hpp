#pragma once
#include "weather.hpp"
#include "ephemeris.hpp"
#include <istream>
#include <optional>
#include <vector>

namespace frog {
struct CameraInput {
    Camera camera;
    std::optional<double> groundHeight;
    double hour{}, seconds{};
    Weather weather{};
    std::optional<SolarTrack> track;
    std::optional<Wind> wind;
};

// One independent frame per row, in input order. Parse the complete list
// before opening any outputs so malformed rows never start a capture.
std::vector<CameraInput> readCameras(std::istream&);
} // namespace frog
