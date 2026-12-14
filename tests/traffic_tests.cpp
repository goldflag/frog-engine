#include "traffic.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

using namespace frog;
namespace {
void check(bool ok, const char* label) {
    if (!ok)
        throw std::runtime_error(label);
}
Vec3 worldPoint(const LandmarkVertex& v) {
    return {v.x, v.y, v.z};
}
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 point(const Vehicle& v) {
    return {v.x, v.y, v.z};
}
Vec3 forward(const Vehicle& v) {
    double c = std::cos(double(v.pitch));
    return {std::sin(double(v.yaw)) * c, std::sin(double(v.pitch)), -std::cos(double(v.yaw)) * c};
}
double det(Vec3 a, Vec3 b) {
    return a.x * b.z - a.z * b.x;
}

// Derive the axle spacing from tyre contact vertices rather than copying
// the model recipe, then test the transformed contact points.
double testMesh(const Landmark& mesh) {
    check(!mesh.indices.empty() && mesh.indices.size() % 3 == 0 && mesh.indices.size() < 3000,
          "triangle budget");
    bool tinted = false, window = false, headlamp = false, taillight = false;
    std::array<bool, 4> tyres{};
    double axle = 0;
    for (auto& v : mesh.vertices) {
        check(v.y >= -.0001f && v.y < 3.5f && std::abs(v.x) < 1.4 && std::abs(v.z) < 4.5, "vehicle bounds");
        check(v.color < 0x2000000u && v.material <= 6, "paint and material");
        if (v.y < .0001) {
            check(std::abs(v.z) > 1. && std::abs(v.x) > .58, "wheel position");
            tyres[2 * (v.x > 0) + (v.z > 0)] = true;
            axle = std::max(axle, std::abs(double(v.z)));
        }
        tinted |= v.color == 0x1ffffffu;
        window |= v.material == 1;
        if (v.material == 5) {
            check(v.z < 0, "headlamps face forward");
            headlamp = true;
        }
        if (v.material == 6) {
            check(v.z > 0, "taillights face backward");
            taillight = true;
        }
    }
    for (bool contact : tyres)
        check(contact, "missing tyre");
    check(tinted && window && headlamp && taillight, "missing vehicle detail");
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        auto& a = mesh.vertices.at(mesh.indices[i]);
        auto& b = mesh.vertices.at(mesh.indices[i + 1]);
        auto& c = mesh.vertices.at(mesh.indices[i + 2]);
        auto n = unit(cross(worldPoint(b) - worldPoint(a), worldPoint(c) - worldPoint(a)));
        check(dot(n, {a.nx, a.ny, a.nz}) > .94, "zero or inverted vehicle triangle");
    }
    return axle;
}
std::optional<double> surface(Vec3 p, Vec3 a, Vec3 b, Vec3 c) {
    Vec3 u = b - a, v = c - a;
    double x = det(p - a, v) / det(u, v), y = det(u, p - a) / det(u, v);
    if (x < -.0001 || y < -.0001 || x + y > 1.0001)
        return {};
    return a.y + x * u.y + y * v.y;
}
struct Slab {
    DeckPanel panel;
    Vec3 center;
    double radius;
};
std::optional<double> slabHeight(const Slab& slab, Vec3 p) {
    if (std::abs(p.x - slab.center.x) > slab.radius || std::abs(p.z - slab.center.z) > slab.radius)
        return {};
    auto& f = slab.panel;
    if (auto hit = surface(p, f.a, f.b, f.c))
        return hit;
    return surface(p, f.a, f.c, f.d);
}

void checkContacts(const std::vector<Slab>& slabs, const std::vector<Vehicle>& cars,
                   const std::vector<double>& axles, Terrain terrain) {
    size_t bridge = 0, urban = 0, north = 0, south = 0, west = 0, east = 0;
    for (auto& car : cars) {
        Vec3 p = point(car), direction = forward(car);
        auto half = axles.at(car.model);
        check(car.color < 0x1000000u && std::isfinite(car.yaw) && std::abs(car.pitch) < .3, "invalid pose");
        if (p.x > 3000 && p.x < 3500 && p.z < 700 && p.z > 250) {
            check(!terrain.bay.empty(), "street vehicles without ground data");
            for (double s : {-half, half}) {
                auto v = p + direction * s;
                check(std::abs(v.y - terrain.surface(fromBayChart(v))) < .01, "street contact");
            }
            ++urban;
            continue;
        }
        for (double side : {-half, half}) {
            auto tyre = p + direction * side;
            for (auto& slab : slabs)
                if (auto y = slabHeight(slab, tyre)) {
                    check(std::abs(*y - tyre.y) < .021, "axle above or below road");
                    break;
                }
        }
        bool supported = false;
        for (auto& slab : slabs) {
            auto y = slabHeight(slab, p);
            if (!y)
                continue;
            auto& face = slab.panel;
            check(std::abs(*y - p.y) < .11, "car leaves the deck");
            Vec3 from = (face.a + face.b) * .5, to = (face.d + face.c) * .5;
            auto heading = unit(to - from);
            int sign = face.direction;
            if (!sign) {
                double gap = det(heading, p - from) / std::hypot(heading.x, heading.z);
                check(std::abs(gap) > 1.48, "touches median");
                sign = gap > 0 ? 1 : -1;
                if (sign > 0)
                    ++south;
                else
                    ++north;
            } else if (sign > 0)
                ++east;
            else
                ++west;
            check(dot(direction, heading) * sign > .989, "incorrect lane direction");
            supported = true;
            break;
        }
        bridge += supported;
    }
    check(north > 65 && south > 65 && west > 195 && east > 120 && bridge > cars.size() * .92,
          "missing crossing traffic");
    check(urban == (terrain.bay.empty() ? 0u : 20u), "downtown loop");
}
bool same(const Vehicle& a, const Vehicle& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z && a.yaw == b.yaw && a.pitch == b.pitch &&
           a.model == b.model && a.color == b.color;
}
// At 30 Hz the fastest car moves less than a metre. This radius is also
// narrower than a lane, so an adjacent car cannot take a missing one's place.
void checkMotion(const std::vector<Vehicle>& byX, const std::vector<Vehicle>& next, Terrain terrain) {
    auto hidden = [&](const Vehicle& v) {
        return terrain.bay.empty() || v.y + 3.5 < terrain.surface(fromBayChart(point(v)));
    };
    std::vector<bool> seen(byX.size());
    for (auto& v : next) {
        auto it = std::lower_bound(byX.begin(), byX.end(), v.x - 1, [](auto& a, float x) { return a.x < x; });
        for (; it != byX.end() && it->x <= v.x + 1; ++it) {
            Vec3 delta = point(v) - point(*it);
            if (dot(delta, delta) > 1)
                continue;
            size_t index = size_t(it - byX.begin());
            check(!seen[index] && v.model == it->model && v.color == it->color, "vehicle identity changed");
            check(length(delta) > .14 && dot(unit(delta), forward(*it)) > .98, "vehicle stalled or jumped");
            seen[index] = true;
            break;
        }
        if (it == byX.end() || it->x > v.x + 1)
            check(hidden(v), "vehicle appeared in view");
    }
    for (size_t i = 0; i < byX.size(); ++i)
        check(seen[i] || hidden(byX[i]), "vehicle disappeared in view");
}
// Separate two oriented rectangles in either vehicle's axes, including the mirrors.
bool separate(const Vehicle& a, const Vehicle& b, const std::vector<Vec3>& extents) {
    auto f = forward(a), g = forward(b);
    Vec3 u{f.x, 0, f.z}, v{g.x, 0, g.z};
    u = unit(u);
    v = unit(v);
    Vec3 x{u.z, 0, -u.x}, y{v.z, 0, -v.x};
    auto first = extents[a.model], second = extents[b.model];
    for (Vec3 axis : {u, v, x, y}) {
        auto covers = std::abs(dot(u, axis)) * first.z + std::abs(dot(v, axis)) * second.z +
                      std::abs(dot(x, axis)) * first.x + std::abs(dot(y, axis)) * second.x;
        if (std::abs(dot(point(a) - point(b), axis)) > covers)
            return true;
    }
    return false;
}

void testTraffic(Terrain terrain) {
    auto meshes = landmarks();
    std::vector<Slab> slabs;
    for (auto& mesh : meshes)
        for (auto& f : mesh.panels) {
            Vec3 c = (f.a + f.b + f.c + f.d) * .25;
            slabs.push_back(
                {f, c, std::max({length(f.a - c), length(f.b - c), length(f.c - c), length(f.d - c)}) + .1});
        }
    check(!slabs.empty(), "no road data");
    Traffic traffic(meshes);
    std::reverse(meshes.begin(), meshes.end());
    Traffic reordered(meshes);
    std::vector<double> axles;
    std::vector<Vec3> extents;
    size_t triangles = 0;
    for (auto& mesh : vehicles()) {
        axles.push_back(testMesh(mesh));
        Vec3 bound{};
        for (auto& v : mesh.vertices) {
            bound.x = std::max(bound.x, std::abs(double(v.x)));
            bound.z = std::max(bound.z, std::abs(double(v.z)));
        }
        extents.push_back(bound);
        triangles += mesh.indices.size() / 3;
    }
    check(axles.size() >= 4 && axles.size() <= 10, "fleet model count");
    std::vector<Vehicle> cars, again;
    for (double time : {-3.4, 0., 33., 63.85, 115., 484.61, 4099., 1.e6}) {
        traffic.sample(time, terrain, cars);
        check(cars.size() < 4096, "instance capacity");
        reordered.sample(time + 59, terrain, again);
        reordered.sample(time, terrain, again);
        check(std::equal(cars.begin(), cars.end(), again.begin(), again.end(), same),
              "replay varies with stream order");
        checkContacts(slabs, cars, axles, terrain);
        std::sort(cars.begin(), cars.end(), [](auto a, auto b) { return a.x < b.x; });
        traffic.sample(time + 1. / 30, terrain, again);
        checkMotion(cars, again, terrain);
        for (size_t i = 0; i < cars.size(); ++i)
            for (size_t j = i + 1; j < cars.size() && cars[j].x < cars[i].x + 9; ++j) {
                Vec3 delta = point(cars[i]) - point(cars[j]);
                if (std::abs(delta.z) > 9)
                    continue;
                check(separate(cars[i], cars[j], extents), "overlapping vehicles");
            }
    }
    std::cout << cars.size() << " vehicles, " << slabs.size() << " panels, " << triangles
              << " model triangles\n";
    traffic.sample(std::numeric_limits<double>::quiet_NaN(), terrain, cars);
    check(cars.empty(), "invalid timestamp");
}
} // namespace

int main(int argc, char** argv) {
    Terrain terrain;
    std::vector<uint16_t> grid;
    if (argc > 1) {
        std::ifstream dem(std::filesystem::path(argv[1]) / "bay.h16.bin", std::ios::binary);
        if (dem) {
            grid.resize(resolution * resolution);
            check(bool(dem.read(reinterpret_cast<char*>(grid.data()), grid.size() * sizeof(uint16_t))),
                  "invalid DEM");
            terrain.bay = grid;
        }
    }
    testTraffic(terrain);
}
