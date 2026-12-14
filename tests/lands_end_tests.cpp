#include "lands_end.hpp"
#include "mesh_builder.hpp"
#include "picking.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string_view>

using namespace frog;
namespace {
void check(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
}
struct LandmarkCase {
    std::string_view name;
    double x, z, low, high;
};
constexpr LandmarkCase sites[] = {
    {"Cliff House", -7115., 1620., 31.1, 32.1},          {"Camera Obscura", -7136.92, 1637.4, 22.42, 23.01},
    {"Sutro Baths", -7109., 1410., 5.48, 5.61},          {"Dutch Windmill", -6713.32, 2508.25, 34.4, 35.8},
    {"Murphy Windmill", -6650.05, 3113.32, 35.03, 36.5},
};

void checkSources() {
    for (auto [x, z, h] : std::array<std::array<float, 3>, 7>{{{-7119.41f, 1611.31f, 7},
                                                               {-7137.99f, 1639.17f, 6},
                                                               {-7089.83f, 1397.55f, 2.3f},
                                                               {-6713.17f, 2508.79f, 13},
                                                               {-6651.46f, 3113.31f, 10},
                                                               {-6629.11f, 3094.49f, 6},
                                                               {-6728.93f, 2499.75f, 6.15f}}}) {
        check(replacesFootprint(x, z, h), "duplicate footprint");
        check(!replacesFootprint(x, z, h + 5), "other vertical part removed");
        check(!replacesFootprint(x + 4, z, h), "nearby feature removed");
    }
    check(!replacesFootprint(-7006.5f, 1528.03f, 8), "restaurant north of the overlook was removed");
    check(!replacesFootprint(-6620.87f, 3072.81f, 4), "unrelated hut removed");
}

Vec3 promenadePoint(double x, double z) {
    Vec3 axis = unit({.419452, 0, .907777});
    return Vec3{-7115, 0, 1620} + axis * z + architecture::cross(architecture::up, axis) * x;
}

void checkGround() {
    std::vector<uint16_t> heights(size_t(resolution) * resolution, 24);
    Terrain t;
    auto point = promenadePoint(-31., -3.);
    check(t.surface(fromBayChart(point)) < 1., "city disabled but boardwalk still active");
    t.bay = heights;
    auto height = [&](Vec3 p) { return t.surface(fromBayChart(p)); };
    check(std::abs(height(point) - 17.93) < .002, "camera below promenade");
    check(std::abs(height(promenadePoint(-36., -3.)) - 2.4) < .002, "outer cliff edge enlarged");
    check(std::abs(height(promenadePoint(-31., -15.)) - 2.4) < .002, "promenade fills its bounding box");
    check(std::abs(height(promenadePoint(6., 22.84)) - 21.09) < .08, "south stair landing");
    check(std::abs(height({-7109, 0, 1410}) - 5.545) < .002, "pool camera below the water");
    check(std::abs(height({-7111, 0, 1413.98}) - 6.11) < .005, "pool divider camera clipping");
    check(std::abs(height({-7112, 0, 1390}) - 3.86) < .002, "north collector merged with main pool");
    check(std::abs(height({-7120.4, 0, 1440}) - 5.89) < .002, "seawall camera clipping");
    check(std::abs(height({-7075, 0, 1460}) - 2.4) < .002, "bank shape lost");
    check(landsEnd::surface(-7109, 1410, 9.1) == 9.1, "ground lowered at a landward bank");
}

void checkModels() {
    CityPicker picker;
    auto pins = landmarkPins();
    auto parts = landmarks();
    size_t triangles = 0, glazing = 0, pools = 0, lamps = 0;
    for (auto c : sites) {
        auto site =
            std::find_if(pins.begin(), pins.end(), [&](const auto& pin) { return pin.name == c.name; });
        check(site != pins.end(), "missing search pin");
        auto p = bayChart(site->target);
        check(std::hypot(p.x - c.x, p.z - c.z) < .25, "search pin off site");
        double peak = 0;
        for (auto& part : parts) {
            if (part.name != c.name)
                continue;
            picker.addLandmarks(std::span(&part, 1));
            triangles += part.indices.size() / 3;
            lamps += part.lights.size();
            for (const auto& v : part.vertices) {
                peak = std::max(peak, double(v.y));
                if (v.material == architecture::office || v.material == architecture::litOffice)
                    ++glazing;
                if (v.material == architecture::lagoon) {
                    ++pools;
                    check(v.ny > .999f && (std::abs(v.y - 5.545) < .001 || std::abs(v.y - 3.86) < .001),
                          "tilted or vertically displaced water");
                }
            }
        }
        if (c.name == "Dutch Windmill" || c.name == "Murphy Windmill")
            check(peak > 43. && peak < 51., "mill missing its sail tips");
    }
    for (auto c : sites) {
        auto p = fromBayChart({c.x, 200, c.z});
        Vec3 eye = position(p.lat, p.lon, p.alt);
        auto hit = picker.intersect(eye, unit(eye) * -1.);
        check(hit && hit->name == c.name && !hit->feature, "mesh could not be selected");
        double height = p.alt - hit->distance;
        check(height >= c.low && height <= c.high, "incorrect roof or water datum");
    }
    check(pools && glazing && lamps, "missing water, glazing or restaurant fixtures");
    check(triangles > 0 && triangles < 145000, "Lands End geometry budget exceeded");
    std::cout << triangles << " triangles on five sites\n";
}
} // namespace

int main() {
    try {
        checkSources();
        checkGround();
        checkModels();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
