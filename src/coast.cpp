#include "coast.hpp"
#include "world.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

namespace frog {
namespace {
Shore sample(std::span<const uint8_t> map, double x, double z) {
    // Match the hardware's bilinear interpolation before decoding. A
    // linear combination of interpolated bytes handles carries correctly.
    auto pixel = [](double m) {
        return std::clamp((m / bayExtent + .5) * coastSide - .5, 0., double(coastSide - 1));
    };
    double u = pixel(x), v = pixel(z);
    int i = std::min(int(u), coastSide - 2), j = std::min(int(v), coastSide - 2);
    auto channel = [&](int k) {
        auto row = [&](int y) {
            int offset = 4 * (y * coastSide + i) + k;
            return std::lerp(float(map[offset]), float(map[offset + 4]), float(u - i));
        };
        return std::lerp(row(j), row(j + 1), float(v - j));
    };
    float h = channel(2) * (8.f / 255);
    return {channel(0) * 4.f + channel(1) * (1.f / 64) - 128.f, h * h, channel(3) * (1.f / 255)};
}
} // namespace

std::vector<uint16_t> coastalSurvey(const std::filesystem::path& folder) {
    const auto path = folder / "bay.outcrops.bin";
    if (!std::filesystem::exists(path))
        return {};
    std::vector<uint16_t> layer(surveyValues);
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    constexpr std::streamoff bytes = surveyValues * sizeof(uint16_t);
    if (stream.tellg() != bytes || !stream.seekg(0).read(reinterpret_cast<char*>(layer.data()), bytes))
        throw std::runtime_error("Invalid bay.outcrops.bin");
    return layer;
}

double surveyHeight(std::span<const uint16_t> field, double east, double south, double ground) {
    double x = (east-surveyX) * (surveySide/surveySpan) - .5;
    double z = (south-surveyZ) * (surveySide/surveySpan) - .5;
    if (field.size() != surveyValues || !(x >= 0 && x < surveySide-1 && z >= 0 && z < surveySide-1))
        return ground;
    int i = int(x), j = int(z);
    auto channel = [&](int k) {
        auto row = [&](int r) {
            auto offset = 4 * (r*surveySide+i) + k;
            return std::lerp(double(field[offset]),double(field[offset+4]),x-i);
        };
        return std::lerp(row(j),row(j+1),z-j)/65535.;
    };
    return std::lerp(ground,surveyTop*channel(0),channel(3));
}

Shore shoreAt(std::span<const uint8_t> map, double east, double south) {
    if (map.size() != coastBytes || !std::isfinite(east) || !std::isfinite(south))
        throw std::invalid_argument("Invalid coastal chart sample");
    return sample(map, east, south);
}

std::vector<uint8_t> coastalMap(const std::filesystem::path& folder, std::span<uint16_t> heights) {
    if (heights.empty() || !std::filesystem::exists(folder / "bay.coast.bin"))
        return {};
    if (heights.size() != resolution * resolution)
        throw std::invalid_argument("Coastal grid requires the 6 m Bay height field");
    std::ifstream stream(folder / "bay.coast.bin", std::ios::ate | std::ios::binary);
    std::vector<uint8_t> field(coastBytes);
    if (stream.tellg() != std::streamoff(coastBytes) ||
        !stream.seekg(0).read(reinterpret_cast<char*>(field.data()), coastBytes))
        throw std::runtime_error("Invalid bay.coast.bin");
    // The marine mask cuts the lidar off at the survey's waterline. In
    // the sandy Ocean Beach reach this leaves an artificial 1–3 m step.
    // Join the exposed strip to chart zero at a measured foreshore grade.
    // Retain the original dunes, cliff ends, roads and every zero sample.
    for (int j = 0; j < resolution; ++j) {
        double z = (j + .5) * 6. - bayExtent * .5;
        if (z < 1650. || z > 11200.)
            continue;
        double reach = smooth(1650., 1860., z) * (1. - smooth(10700., 11200., z));
        for (int i = 0; i < resolution / 4 + 160; ++i) {
            auto& h = heights[j * resolution + i];
            if (h == 0 || h > 43)
                continue;
            double x = (i + .5) * 6. - bayExtent * .5;
            auto shore = sample(field, x, z);
            double weight = reach * smooth(.36, .55, shore.exposure) * smooth(-53., -20., shore.distance) *
                            (1. - smooth(34., 43., h));
            double grade = std::max(1., -.389 * shore.distance);
            h = uint16_t(std::round(std::lerp(double(h), std::min(double(h), grade), weight)));
        }
    }
    return field;
}
} // namespace frog
