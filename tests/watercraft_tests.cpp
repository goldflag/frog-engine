#include "watercraft.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>

using namespace frog;
namespace {
void check(bool ok, const char* msg) {
    if (!ok)
        throw std::runtime_error(msg);
}
struct Bounds {
    double distance{}, height{};
    bool wake{};
};
Bounds geometry(const Landmark& mesh) {
    check(!mesh.indices.empty() && mesh.indices.size() % 3 == 0 && mesh.panels.empty(),
          "empty or malformed boat");
    Bounds bounds;
    bool submerged = false, painted = false, left = false, right = false, middle = false;
    for (auto& v : mesh.vertices) {
        check(v.color <= 0x1ffffff && v.material <= 7 && std::abs(length({v.nx, v.ny, v.nz}) - 1.) < 1.e-5,
              "invalid material or normal");
        check(std::abs(v.x) < 40. && std::abs(v.z) < 130. && v.y > -5 && v.y < 50, "boat size");
        bounds.distance = std::max(bounds.distance, std::hypot(double(v.x), double(v.z)));
        bounds.height = std::max(bounds.height, double(v.y));
        painted |= v.color == 0x1ffffff;
        submerged |= v.y < 0;
        if (v.material == 7) {
            bounds.wake = true;
            check(v.ny > .999 && v.y == .2f && v.z > 0 && v.u * v.x >= 0 && std::abs(v.u) <= 1 && v.v >= 0 &&
                      v.v <= 1,
                  "wake orientation");
            left |= v.u == -1 && v.v == 1;
            right |= v.u == 1 && v.v == 1;
            middle |= v.u == 0 && v.v == 0;
        }
    }
    check(submerged && painted && bounds.height > 5., "boat misses the waterline or instance paint");
    check(!bounds.wake || (left && right && middle), "wake UV extent");
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        auto at = [&](size_t j) -> const LandmarkVertex& { return mesh.vertices.at(mesh.indices[i + j]); };
        auto point = [&](size_t j) {
            auto& v = at(j);
            return Vec3{v.x, v.y, v.z};
        };
        auto b = point(1) - point(0), c = point(2) - point(0);
        Vec3 n = unit({b.y * c.z - b.z * c.y, b.z * c.x - b.x * c.z, b.x * c.y - b.y * c.x});
        for (int j = 0; j < 3; j++) {
            auto& v = at(j);
            check(dot(n, {v.nx, v.ny, v.nz}) > .95, "inverted or degenerate triangle");
        }
    }
    return bounds;
}

// Paint conservative discs around every pose on the same raster as the
// coastline. Keep each cell occupied even when a boat has moved on, so a
// phase change can never make two routes cross. Include the wake, half a
// second of travel at 16 m/s and the half-diagonal of a texel.
class Chart {
    std::vector<uint8_t> water, owner;

  public:
    explicit Chart(const std::filesystem::path& data) : owner(resolution * resolution) {
        if (std::ifstream file(data / "bay.water.bin", std::ios::binary); file) {
            water.resize(owner.size());
            check(bool(file.read(reinterpret_cast<char*>(water.data()), water.size())), "water mask size");
        } else
            std::cout << "Bay water mask absent, skipping coastline check\n";
        if (std::ifstream heights(data / "bay.h16.bin", std::ios::binary); heights) {
            if (water.empty())
                water.assign(owner.size(), 255);
            std::array<uint16_t, resolution> row;
            for (int j = 0; j < resolution; j++) {
                check(bool(heights.read(reinterpret_cast<char*>(row.data()), sizeof(row))),
                      "height raster size");
                for (int i = 0; i < resolution; i++)
                    if (row[i] > 0)
                        water[j * resolution + i] = 0;
            }
        }
    }
    void occupy(const Vehicle& boat, Bounds bounds, size_t id) {
        constexpr double pixel = bayExtent / resolution;
        double r = bounds.distance + 8. + .71 * pixel;
        check(std::max(std::abs(boat.x), std::abs(boat.z)) + r < bayExtent * .5, "left Bay chart");
        for (Vec3 pier :
             {Vec3{-3945, 0, -2337}, Vec3{-4063, 0, -3614}, Vec3{4145, 0, 250}, Vec3{4600, 0, -288},
              Vec3{4845, 0, -577}, Vec3{5089, 0, -865}, Vec3{5544, 0, -1404}, Vec3{6546, 0, -2476}}) {
            check(std::hypot(boat.x - pier.x, boat.z - pier.z) > r + 55, "near bridge pier");
        }
        if (std::abs(boat.x + 4000) < r + 250)
            check(bounds.height < 40., "tall ship near Golden Gate");
        double x = boat.x / pixel + resolution * .5 - .5, z = boat.z / pixel + resolution * .5 - .5;
        r /= pixel;
        for (int row = int(std::ceil(z - r)); row <= z + r; row++) {
            double span = std::sqrt(std::max(0., r * r - (row - z) * (row - z)));
            for (int col = int(std::ceil(x - span)); col <= x + span; col++) {
                size_t cell = row * resolution + col;
                check(water.empty() || water[cell] == 255, "vessel or wake outside open water");
                check(!owner[cell] || owner[cell] == id, "swept routes overlap");
                owner[cell] = uint8_t(id);
            }
        }
    }
};

void routes(const std::filesystem::path& data) {
    auto meshes = watercraft();
    check(meshes.size() >= 4 && meshes.size() <= 8, "fleet variety");
    std::vector<Bounds> bounds;
    for (auto& mesh : meshes)
        bounds.push_back(geometry(mesh));
    auto first = sail(0), prev = sail(-1);
    check(!first.empty() && first.size() <= 128 && first.size() == prev.size(), "vessel count");
    check(sail(std::numeric_limits<double>::infinity()).empty(), "invalid time");
    Chart chart(data);
    size_t triangles = 0, anchors = 0;
    std::vector<double> speed(first.size()), turn(first.size());
    std::vector<bool> loop(first.size());
    for (size_t i = 0; i < first.size(); i++) {
        triangles += meshes.at(first[i].model).indices.size() / 3;
        anchors += !bounds.at(first[i].model).wake;
    }
    check(triangles < 33000 && anchors >= 2, "fleet budget or missing anchored ships");
    std::cout << first.size() << " boats, " << triangles << " instanced triangles\n";
    // All routes must complete at least one lap. Require a full revolution
    // followed by a return to within a second's travel of the initial pose.
    bool approach = false, returnPass = false;
    for (int t = 0; t <= 3600; t++) {
        auto now = sail(t);
        check(now.size() == first.size(), "changing vessel count");
        for (size_t i = 0; i < now.size(); i++) {
            auto& m = now[i];
            auto box = bounds.at(m.model);
            check(m.model == first[i].model && m.color == first[i].color && m.color < 0x1000000 &&
                      std::isfinite(m.yaw) && m.pitch == 0 && m.y == 0,
                  "pose or appearance");
            Vec3 step{m.x - prev[i].x, 0, m.z - prev[i].z};
            auto v = length(step);
            if (!t)
                speed[i] = v;
            if (!loop[i])
                chart.occupy(m, box, i + 1);
            if (box.wake) {
                check(v > 1 && v < 16 && std::abs(v - speed[i]) < .02, "speed discontinuity");
                check(dot(unit(step), {std::sin(m.yaw), 0, -std::cos(m.yaw)}) > .997, "wake heading");
                turn[i] += std::remainder(m.yaw - prev[i].yaw, 360 * rad);
                if (std::abs(turn[i]) > 350 * rad &&
                    std::hypot(m.x - first[i].x, m.z - first[i].z) <= speed[i] + .02)
                    loop[i] = true;
            } else {
                check(v == 0 && m.yaw == prev[i].yaw && box.height > 30., "anchored ship drift");
                loop[i] = true;
            }
            if (box.wake && box.distance > 90 && m.yaw < -1.4) {
                if (t == 109 && std::hypot(m.x + 3764, m.z + 3065) < 60)
                    approach = true;
                if (t == 164 && std::hypot(m.x + 4358, m.z + 3065) < 60)
                    returnPass = true;
            }
        }
        prev = std::move(now);
    }
    for (bool complete : loop)
        check(complete, "incomplete route");
    check(approach && returnPass, "ferry missing from bridge shots");
    auto rewind = sail(0);
    for (size_t i = 0; i < first.size(); i++)
        check(first[i].x == rewind[i].x && first[i].z == rewind[i].z && first[i].yaw == rewind[i].yaw,
              "nondeterministic replay");
}
} // namespace
int main(int argc, char** argv) {
    check(argc == 2, "expected data directory");
    routes(argv[1]);
}
