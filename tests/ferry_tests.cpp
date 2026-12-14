#include "ferries.hpp"
#include "city_stream.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iostream>
#include <limits>
#include <map>
#include <stdexcept>
#include <thread>

using namespace frog;
namespace {
void check(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
struct Bounds {
    double beam{}, depth{}, height{}, stern{1000}, initial{}, tail{}, spread{};
};
Bounds inspect(const Landmark& mesh) {
    check(!mesh.name.empty() && !mesh.indices.empty() && mesh.indices.size() % 3 == 0 && mesh.panels.empty(),
          "malformed ferry mesh");
    Bounds b;
    bool immersed = false, painted = false, glass = false;
    unsigned wake = 0;
    for (auto& v : mesh.vertices) {
        check(v.material <= 7 && v.color <= 0x1ffffff && std::abs(length({v.nx, v.ny, v.nz}) - 1.) < 1.e-5,
              "invalid paint or normal");
        check(std::abs(v.x) < 36 && std::abs(v.z) < 160 && v.y > -2 && v.y < 23, "invalid ferry dimensions");
        if (v.material == 7) {
            check(v.y == .2f && v.ny > .999 && v.z > 0 && v.x * v.u >= 0 && std::abs(v.u) <= 1 && v.v >= 0 &&
                      v.v <= 1,
                  "invalid wake coordinates");
            if (v.v == 0 || v.v == 1)
                wake |= 1u << (int(v.u) + 1 + 3 * int(v.v));
            if (v.v == 0)
                b.initial = std::max(b.initial, std::abs(double(v.x)));
            b.stern = std::min(b.stern, double(v.z));
            b.tail = std::max(b.tail, double(v.z));
            b.spread = std::max(b.spread, std::abs(double(v.x)));
        } else {
            b.beam = std::max(b.beam, std::abs(double(v.x)));
            b.depth = std::max(b.depth, std::abs(double(v.z)));
            b.height = std::max(b.height, double(v.y));
            immersed |= v.y < 0;
            painted |= v.color == 0x1ffffff;
            glass |= v.material == 1;
        }
    }
    check(immersed && painted && glass && b.height > 3. && wake == 63 && b.stern < b.depth &&
              b.stern > b.depth * .85 && b.tail > b.depth * 2 && b.spread > b.initial,
          "missing waterline, livery, glazing or wake");
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        auto vertex = [&](int j) -> const LandmarkVertex& {
            return mesh.vertices.at(mesh.indices.at(i + j));
        };
        auto point = [&](int j) {
            auto& v = vertex(j);
            return Vec3{v.x, v.y, v.z};
        };
        auto n = unit(architecture::cross(point(1) - point(0), point(2) - point(0)));
        for (int j = 0; j < 3; ++j) {
            auto& v = vertex(j);
            check(dot(n, {v.nx, v.ny, v.nz}) > .95, "degenerate triangle or inverted normal");
        }
    }
    std::cout << mesh.name << "  " << mesh.indices.size() / 3 << " triangles, height " << b.height << " m\n";
    return b;
}

struct Footprint {
    Vec3 p, side, aft;
    double width, depth;
    double reach(Vec3 axis) const {
        return std::abs(dot(side, axis)) * width + std::abs(dot(aft, axis)) * depth;
    }
    bool overlaps(const Footprint& other) const {
        for (auto axis : {side, aft, other.side, other.aft})
            if (std::abs(dot(p - other.p, axis)) > reach(axis) + other.reach(axis) + .3)
                return false;
        return true;
    }
};
Footprint hull(const Vehicle& v, const Bounds& b) {
    double s = std::sin(v.yaw), c = std::cos(v.yaw);
    return {{v.x, 0, v.z}, {c, 0, s}, {-s, 0, c}, b.beam, b.depth};
}

// The same streamed water polygons, bridge spans and Tower Bridge openings
// as the renderer. Keep the checks offline and allow an uninstalled starter.
struct Chart {
    struct Deck {
        Vec3 start, axis;
        double length, width, clearance;
        uint32_t flags;
    };
    Geo eye;
    std::filesystem::path root;
    VectorIO reader;
    std::map<std::pair<int, int>, std::vector<uint8_t>> masks;
    std::vector<Deck> bridges;
    std::vector<Footprint> piers;
    double parallel;
    int missing{};

    Vec3 local(Geo at) const { return {(at.lon - eye.lon) * parallel, 0, (eye.lat - at.lat) * radius * rad}; }
    Chart(Geo at, const std::filesystem::path& data)
        : eye(at), root(data / "vectors"), reader(root, false),
          parallel(radius * rad * std::cos(at.lat * rad)) {
        if (eye.lat > 51) {
            double c = std::cos(22.65 * rad), s = std::sin(22.65 * rad);
            Vec3 axis{-s, 0, c};
            for (double sign : {-1., 1.})
                piers.push_back(
                    {local({51.505516, -.075365}) + axis * (sign * 41.3), {c, 0, s}, axis, 28.71, 11.21});
        }
    }

    void load(int x, int y, std::vector<uint8_t>& mask) {
        if (!std::filesystem::is_regular_file(root / "14" / std::to_string(x) /
                                              (std::to_string(y) + ".city"))) {
            ++missing;
            return;
        }
        std::array keys{TileKey{14, x, y}};
        reader.request(keys);
        auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        auto tile = reader.pop();
        while (!tile) {
            check(!reader.stats().failures && std::chrono::steady_clock::now() < until,
                  "vector tile read failed");
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            tile = reader.pop();
        }
        for (auto span : tile->bridges) {
            Vec3 start = local(tileLocation(*tile, span.begin)),
                 d = local(tileLocation(*tile, span.end)) - start;
            Vec3 axis = unit(d);
            bridges.push_back({start, axis, length(d), span.width, span.clearance, span.flags});
            if (length(d) >= 73.) // deck.vert puts two piers under a long span.
                for (double t : {1. / 3., 2. / 3.})
                    piers.push_back({start + d * t, {axis.z, 0, -axis.x}, axis, span.width * .36, 1.35});
        }
        mask.reserve(vectorGroundSide * vectorGroundSide);
        for (size_t i = 1; i < tile->ground.size(); i += 4)
            mask.push_back(tile->ground[i]);
    }

    void water(const Footprint& f, const Bounds& b) {
        auto ll = Geo{eye.lat - f.p.z / (radius * rad), eye.lon + f.p.x / parallel};
        auto base = mercator(ll, 14);
        double scale = (1 << 14) / (360. * radius * rad * std::cos(ll.lat * rad));
        auto strip = [&](double z, double width) {
            int steps = int(std::ceil(width / 1.5));
            for (int i = -steps; i <= steps; ++i) {
                auto p = f.side * (width * i / steps) + f.aft * z;
                double x = base.x + p.x * scale, y = base.y + p.z * scale;
                auto [entry, fresh] = masks.try_emplace(std::pair{int(x), int(y)});
                auto& mask = entry->second;
                if (fresh)
                    load(int(x), int(y), mask);
                if (mask.empty())
                    continue;
                auto cell = [](double value) { return int((value - int(value)) * vectorGroundSide); };
                if (mask[cell(y) * vectorGroundSide + cell(x)] < 254) {
                    std::cerr << "Dry raster at " << ll.lat - p.z / (radius * rad) << ", "
                              << ll.lon + p.x / parallel << " aft " << z << " m\n";
                    check(false, "ferry or wake crosses mapped shore");
                }
            }
        };
        for (int i = -4; i <= 4; i++)
            strip(f.depth * i / 4., f.width);
        for (int i = 1; i <= 8; i++)
            strip(std::lerp(b.stern, b.tail, i / 8.), std::lerp(b.initial, b.spread, i / 8.));
    }

    void clearance(const Footprint& f, double height) const {
        for (auto& pier : piers)
            check(!f.overlaps(pier), "boat strikes bridge pier");
        for (auto& deck : bridges) {
            Vec3 cross{deck.axis.z, 0, -deck.axis.x};
            Vec3 d = f.p - deck.start;
            if (std::abs(dot(d, cross)) > deck.width * .5 + f.reach(cross))
                continue;
            double a = dot(d, deck.axis), r = f.reach(deck.axis);
            if (a + r < 0 || a - r > deck.length)
                continue;
            double ramp = std::min(.39 * deck.length, 6. * deck.clearance);
            double scale = 1.;
            if (deck.flags & 8)
                scale = std::min(scale, (a - r) / ramp);
            if (deck.flags & 16)
                scale = std::min(scale, (deck.length - a - r) / ramp);
            check(height + .12 < deck.clearance * scale - ((deck.flags & 4) ? .46 : 1.17),
                  "boat intersects bridge deck");
        }
    }
};

std::vector<Vehicle> sample(Geo eye, double time) {
    std::vector<Vehicle> out;
    sailRivers(eye, time, out);
    return out;
}

void city(Geo eye, const std::vector<Bounds>& fleet, const std::filesystem::path& data) {
    auto first = sample(eye, 0.), prev = sample(eye, -1.);
    check(!first.empty() && first.size() == prev.size() && first.size() < 24,
          "unexpected city traffic count");
    Chart chart(eye, data);
    std::vector<double> speed(first.size()), turn(first.size());
    std::vector<bool> closed(first.size());
    bool bridge = false, cruiser = false;
    for (int t = 0; t <= 3000; ++t) {
        auto now = sample(eye, t);
        check(now.size() == first.size(), "traffic pops in or out");
        for (size_t i = 0; i < now.size(); ++i) {
            auto v = now[i], before = prev[i];
            auto b = fleet.at(v.model);
            auto f = hull(v, b);
            check(v.y == eye.alt && !v.pitch && v.model == before.model && v.color == before.color &&
                      v.color < 0x1000000,
                  "waterline or appearance changed");
            auto delta = Vec3{v.x - before.x, 0, v.z - before.z};
            double pace = length(delta);
            check(pace > 1.7 && pace < 11. && (!t || std::abs(pace - speed[i]) < .60), "speed discontinuity");
            check(dot(unit(delta), f.aft) < -.995, "heading discontinuity");
            speed[i] = pace;
            turn[i] += std::remainder(v.yaw - before.yaw, 360 * rad);
            if (std::abs(turn[i]) > 350 * rad && std::hypot(first[i].x - v.x, first[i].z - v.z) <= pace + .01)
                closed[i] = true;
            for (size_t j = 0; j < i; ++j)
                check(!f.overlaps(hull(now[j], fleet.at(now[j].model))), "boats overlap");
            chart.water(f, b);
            chart.clearance(f, b.height);
            if (t == 52 && length(chart.local({51.505516, -.075365}) - f.p) < 26.)
                bridge = true;
            if (t == 0 && length(chart.local({51.50545, -.121005}) - f.p) < 12. && f.aft.z < -.8)
                cruiser = true;
        }
        prev = std::move(now);
    }
    if (eye.lat > 51)
        check(bridge && cruiser, "London flight or photo timing");
    Geo shifted{eye.lat + .006, eye.lon + .003, 200};
    auto other = sample(shifted, 0.);
    auto reset = sample(eye, 0.);
    check(other.size() == first.size() && reset.size() == first.size(), "lost nearby traffic");
    for (size_t i = 0; i < first.size(); ++i) {
        check(closed[i], "route never closes");
        auto v = reset[i], u = other[i];
        check(v.x == first[i].x && v.z == first[i].z && v.yaw == first[i].yaw, "clock rewind");
        auto p = chart.local({shifted.lat - u.z / (radius * rad),
                              shifted.lon + u.x / (radius * rad * std::cos(shifted.lat * rad))});
        check(std::hypot(p.x - v.x, p.z - v.z) < .005 && v.y == u.y && u.yaw == v.yaw,
              "movement after rebasing");
    }
    std::cout << first.size() << " boats, " << chart.masks.size() - chart.missing << " mapped pages, "
              << chart.missing << " pages absent\n";
}
} // namespace
int main(int argc, char** argv) try {
    std::filesystem::path data = argc > 1 ? argv[1] : "data";
    std::vector<Bounds> fleet;
    for (auto& mesh : riverFleet())
        fleet.push_back(inspect(mesh));
    check(fleet.size() >= 4 && fleet.size() <= 10, "fleet budget");
    Geo london{51.506, -.10};
    for (Geo g : {london, Geo{48.861, 2.315, seineLevel}, Geo{40.706, -74.016}, Geo{35.66, 139.77}})
        city(g, fleet, data);
    auto out = sample(london, 0.);
    auto count = out.size();
    sailRivers(london, std::numeric_limits<double>::infinity(), out);
    sailRivers({0., 0., 100}, 0., out);
    check(out.size() == count, "invalid clock or unrelated location changed output");
    sailRivers(london, 1., out);
    check(out.size() == 2 * count, "existing traffic was overwritten");
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
