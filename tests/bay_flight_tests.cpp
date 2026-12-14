#include "bay_flight.hpp"
#include "district.hpp"
#include "landmarks.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <unordered_map>

namespace {
using namespace frog;

void require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

constexpr int fps = 60;
constexpr double margin = 20.;
// Index the lens positions once. Testing every triangle in the bridge
// against only its nearby camera samples keeps this independent of Vulkan.
struct Track {
    std::unordered_map<int, std::vector<Vec3>> cells;
    static int cell(double v) { return int(std::floor(v / 32.)); }
    static int key(int x, int z) { return x + z * 2048; }
    void add(Vec3 p) { cells[key(cell(p.x), cell(p.z))].push_back(p); }

    template <typename Check>
    void near(double left, double right, double north, double south, Check check) const {
        for (int z = cell(north - margin); z <= cell(south + margin); z++)
            for (int x = cell(left - margin); x <= cell(right + margin); x++) {
                auto it = cells.find(key(x, z));
                if (it == cells.end())
                    continue;
                for (auto p : it->second)
                    if (p.x >= left - margin && p.x <= right + margin && p.z >= north - margin &&
                        p.z <= south + margin)
                        check(p);
            }
    }
};

Track checkFlight(Terrain terrain) {
    Track track;
    Camera prev = bayFlight(0.);
    Vec3 velocity{};
    double minGround = 1000, maxSpeed = 0, maxAccel = 0, maxTurn = 0;
    require(geographic(prev.eye).alt > 1.e7, "start in orbit");
    // Cover the route and one complete lap of the trailing downtown orbit.
    for (int i = 1; i <= int((bayFlightSeconds + 180.) * fps); i++) {
        double t = double(i) / fps;
        Camera c = bayFlight(t);
        auto delta = (c.eye - prev.eye) * fps;
        auto p = bayChart(geographic(c.eye));
        require(std::isfinite(p.y) && c.fov > 35 * rad && c.fov < 70 * rad, "finite flight and lens");
        maxTurn = std::max(maxTurn, length(c.forward() - prev.forward()) * fps / rad);
        require(std::abs(c.fov - prev.fov) * fps < 4 * rad, "smooth focal length");
        if (t <= 20.)
            require(p.y < geographic(prev.eye).alt, "continuous descent");
        if (t > 20.) {
            maxSpeed = std::max(maxSpeed, length(delta));
            maxAccel = std::max(maxAccel, length(delta - velocity) * fps);
            require(length(delta) > 40., "uninterrupted flight");
            if (t >= 114 && t <= 130) {
                double x = -3944.55 + (p.z + 2336.62) * (118. / 1277.48);
                require(std::abs(p.x - x) < 2. && p.y > 90. && p.y < 98., "Golden Gate alignment");
            }
        }
        if (p.y < 1200.) {
            track.add(p);
            minGround = std::min(minGround, p.y - terrain.surface(geographic(c.eye)));
            auto eye = c.eye;
            c.constrain(terrain);
            require(length(c.eye - eye) < 1.e-5, "camera forced up by terrain");
        }
        prev = c;
        velocity = delta;
    }
    std::cout << "Max speed " << maxSpeed << " m/s, acceleration " << maxAccel << " m/s^2, turn " << maxTurn
              << " deg/s, ground clearance " << minGround << " m\n";
    require(maxSpeed < 180. && maxAccel < 30. && maxTurn < 15., "smooth route and orbit joins");
    auto end = bayFlight(bayFlightSeconds);
    require(length(end.eye - prev.eye) < 1.e-5 && length(end.forward() - prev.forward()) < 1.e-6,
            "closed orbit");
    return track;
}

double toSegment(Vec3 p, Vec3 a, Vec3 b) {
    auto ab = b - a;
    return length(p - (a + ab * std::clamp(dot(p - a, ab) / std::max(1.e-12, dot(ab, ab)), 0., 1.)));
}

void checkLandmarks(const Track& track) {
    double closest = margin;
    auto cross = [](Vec3 a, Vec3 b) {
        return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    };
    for (auto& part : landmarks()) {
        auto point = [&](size_t i) {
            const auto& v = part.vertices.at(part.indices.at(i));
            return Vec3{v.x, v.y, v.z};
        };
        for (size_t i = 0; i < part.indices.size(); i += 3) {
            auto a = point(i), b = point(i + 1), c = point(i + 2);
            auto lo = std::min({a.y, b.y, c.y}) - closest, hi = std::max({a.y, b.y, c.y}) + closest;
            track.near(std::min({a.x, b.x, c.x}), std::max({a.x, b.x, c.x}), std::min({a.z, b.z, c.z}),
                       std::max({a.z, b.z, c.z}), [&](Vec3 p) {
                           if (p.y < lo || p.y > hi)
                               return;
                           // A projection inside the triangle uses the normal distance,
                           // otherwise the closest point lies on one of the three sides.
                           auto n = cross(b - a, c - a);
                           auto inside = [&](Vec3 u, Vec3 v) { return dot(n, cross(v - u, p - u)) >= 0.; };
                           if (dot(n, n) > 1.e-14 && inside(a, b) && inside(b, c) && inside(c, a))
                               closest = std::min(closest, std::abs(dot(p - a, unit(n))));
                           else
                               closest = std::min(
                                   {closest, toSegment(p, a, b), toSegment(p, b, c), toSegment(p, c, a)});
                       });
        }
    }
    std::cout << "Minimum landmark clearance " << closest << " m\n";
    require(closest > 6., "too close to a bridge or landmark");
}

void checkDistrict(const Track& track, Terrain terrain, const std::filesystem::path& data) {
    auto scene = loadDistrict(data, terrain);
    double closest = margin;
    for (auto& b : scene.buildings) {
        double r = b.center.w;
        track.near(b.center.x - r, b.center.x + r, b.center.z - r, b.center.z + r, [&](Vec3 p) {
            // Enclose the tallest rooftop service core in the prism as well.
            double roof =
                b.center.y + (b.equipment.z > 1.7 ? std::clamp(.276 * b.equipment.z, .96, 5.2) : 0.);
            double dy = std::max({p.y - roof, b.base - p.y, 0.});
            if (dy >= closest)
                return;
            p.y = 0;
            double gap = closest;
            bool inside = false;
            for (uint32_t i = 0; i < b.count; i++) {
                auto a = scene.points[b.first + i], c = scene.points[b.first + (i + 1) % b.count];
                if ((a.z > p.z) != (c.z > p.z) && p.x < a.x + (p.z - a.z) * (c.x - a.x) / (c.z - a.z))
                    inside = !inside;
                gap = std::min(gap, toSegment(p, {a.x, 0, a.z}, {c.x, 0, c.z}));
            }
            closest = std::min(closest, std::hypot(dy, inside ? 0. : gap));
        });
    }
    std::cout << "Minimum footprint clearance " << closest << " m\n";
    require(closest > 6., "too close to an extruded building");
    // Conservatively enclose each tree in a cylinder.
    double foliage = margin;
    for (auto c : scene.trees) {
        double x = (c.position & 65535) * .375 - bayExtent * .5;
        double z = (c.position >> 16) * .375 - bayExtent * .5;
        double height = (c.traits & 255) * .25;
        double top = terrain.surface(fromBayChart({x, 0, z})) + height;
        double r = height * .55;
        track.near(x - r, x + r, z - r, z + r, [&](Vec3 p) {
            foliage = std::min(
                foliage, std::hypot(std::max(0., p.y - top), std::max(0., std::hypot(p.x - x, p.z - z) - r)));
        });
    }
    require(foliage > 5., "too close to a tree");
}
} // namespace

int main(int argc, char** argv) {
    require(argc == 2, "expected data directory");
    const std::filesystem::path data = argv[1];
    std::vector<uint16_t> heights;
    if (std::ifstream file(data / "bay.h16.bin", std::ios::binary); file) {
        heights.resize(resolution * resolution);
        require(bool(file.read(reinterpret_cast<char*>(heights.data()), heights.size() * sizeof(uint16_t))),
                "bay DEM");
    }
    Terrain terrain{};
    terrain.bay = heights;
    auto track = checkFlight(terrain);
    checkLandmarks(track);
    if (!heights.empty() && std::filesystem::exists(data / "bay.buildings.bin"))
        checkDistrict(track, terrain, data);
}
