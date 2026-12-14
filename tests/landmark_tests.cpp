#include "landmarks.hpp"
#include "world.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <stdexcept>

using namespace frog;
namespace {
void require(bool value, const char* message) {
    if (!value)
        throw std::runtime_error(message);
}
Vec3 positionOf(const LandmarkVertex& v) {
    return {v.x, v.y, v.z};
}
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
size_t checkMesh(const Landmark& m) {
    require(!m.vertices.empty() && !m.indices.empty() && m.indices.size() % 3 == 0,
            "empty or truncated mesh");
    for (auto& v : m.vertices) {
        require(std::abs(v.x) < 12288 && std::abs(v.z) < 12288 && v.y >= -10 && v.y < 600, "outside chart");
        require(std::isfinite(v.u) && std::isfinite(v.v), "invalid material coordinates");
        require(v.color < 0x1000000 && (v.material <= 6 || v.material == 8 || v.material == 9 ||
                                        (v.material >= 33 && v.material <= 35) || v.material == 37 ||
                                        v.material == 38 || (v.material >= 42 && v.material <= 46)),
                "invalid material");
        require(std::abs(length({v.nx, v.ny, v.nz}) - 1) < 1.e-5, "non-unit normal");
    }
    for (size_t i = 0; i < m.indices.size(); i += 3) {
        auto at = [&](int j) -> const LandmarkVertex& { return m.vertices.at(m.indices[i + j]); };
        Vec3 a = positionOf(at(0)), b = positionOf(at(1)), c = positionOf(at(2));
        Vec3 n = unit(cross(b - a, c - a));
        for (int j = 0; j < 3; ++j) {
            auto& v = at(j);
            require(dot(n, {v.nx, v.ny, v.nz}) > .5, "degenerate or inverted triangle");
        }
    }
    return m.indices.size() / 3;
}

void footprintTests() {
    // Mean of each source ring as consumed by district.cpp, including the Ferry
    // Building's asymmetric footprint and the adjoining low house at Sutro.
    require(replacesFootprint(2654.91f, -240.88f, 260), "pyramid replaced");
    require(replacesFootprint(3169.89f, 358.93f, 326), "Salesforce replaced");
    require(replacesFootprint(2386.92f, -1041.48f, 64), "Coit replaced");
    require(replacesFootprint(3465.48f, -274.24f, 15), "ferry hall replaced");
    require(replacesFootprint(-1744.45f, 4198.58f, 298), "Sutro replaced");
    require(replacesFootprint(-1353.98f, -1102.89f, 48), "rotunda replaced");
    require(replacesFootprint(3315.1f, 359.9f, 244.4f), "181 Fremont replaced");
    require(replacesFootprint(3164.1f, 442.8f, 30), "transit center replaced");
    require(!replacesFootprint(-1767.5f, 4196.8f, 3.1f) && !replacesFootprint(2655, -241, 5),
            "adjoining structure removed");
}

// Project data checks use the height above ground. Mesh checks use the chart
// position and absolute height, so a missing model or a lost datum both fail.
void silhouetteTests(const std::vector<Landmark>& scene) {
    auto check = [&](double x, double z, double radius, double height, const char* name) {
        double top = -1;
        for (auto& m : scene)
            for (auto& v : m.vertices) {
                double dx = v.x - x, dz = v.z - z;
                if (dx * dx + dz * dz <= radius * radius)
                    top = std::max(top, double(v.y));
            }
        require(std::abs(top - height) < 2., name);
    };
    check(941, -3698, 5, 70.8, "Alcatraz light");
    check(797, -3844, 7, 58.45, "Alcatraz tank");
    check(885, -3739, 10, 54., "Alcatraz roof lanterns");
    check(2655, -241, 18, 265, "Pyramid spire");
    check(3170, 359, 32, 331, "Salesforce crown");
    check(2387, -1042, 10, 155, "Coit lantern");
    check(3462, -272, 10, 75, "Ferry Building clock tower");
    check(-1744, 4199, 24, 553, "Sutro antennas");
    check(-1353, -1103, 10, 52, "Palace of Fine Arts dome");
    check(3310, 360, 25, 249, "181 Fremont spire");
    auto park = rooftopGarden();
    require(park.size() > 160, "Salesforce Park planting");
    for (auto& plant : park)
        require(std::abs(plant.center.y - 27.38) < .001 && plant.height >= 4. && plant.height < 10.,
                "Salesforce Park canopy height");
    check(-3945, -2337, 19, 228, "Golden Gate south tower");
    check(-4063, -3614, 19, 228, "Golden Gate north tower");
    check(4145, 250, 20, 160, "western Bay Bridge tower");
    check(6546, -2476, 20, 160, "eastern Bay Bridge tower");
}

// Cast a vertical ray against upward-facing triangles.
double topAt(const std::vector<Landmark>& scene, Vec3 p, auto accept) {
    double y = -1000;
    auto det = [](Vec3 a, Vec3 b) { return a.x * b.z - b.x * a.z; };
    for (auto& m : scene)
        for (size_t i = 0; i < m.indices.size(); i += 3) {
            auto& v = m.vertices[m.indices[i]];
            if (v.ny < .7 || !accept(v))
                continue;
            auto a = positionOf(v), b = positionOf(m.vertices[m.indices[i + 1]]) - a,
                 c = positionOf(m.vertices[m.indices[i + 2]]) - a;
            double u = det(p - a, c) / det(b, c), w = det(b, p - a) / det(b, c);
            if (u >= -.0001 && w >= -.0001 && u + w <= 1.0001)
                y = std::max(y, a.y + b.y * u + c.y * w);
        }
    return y;
}
double roadAt(const std::vector<Landmark>& scene, Vec3 p) {
    return topAt(scene, p, [](const LandmarkVertex& v) { return v.material == 3; });
}
// Groups are spatial chunks, so the order is independent of the direction of travel.
// Every adjacent pair must agree at both curbs, even where lane widths change.
void laneTests(const std::vector<Landmark>& scene) {
    std::array<std::vector<DeckPanel>, 4> decks;
    for (const auto& m : scene)
        for (const auto& panel : m.panels) {
            int group = panel.a.x < 0 ? 0 : panel.a.x < 5900 ? 1 : panel.direction > 0 ? 2 : 3;
            constexpr int directions[] = {0, -1, 1, -1};
            require(panel.direction == directions[group], "incorrect traffic direction");
            require(panel.lanes == (group == 0 ? 6 : 5), "incorrect traffic lanes");
            require(cross(panel.b - panel.a, panel.c - panel.a).y > 0, "road corners reversed");
            decks[group].push_back(panel);
        }
    for (size_t k = 0; k < decks.size(); ++k) {
        auto& deck = decks[k];
        require(!deck.empty(), "missing traffic deck");
        std::sort(deck.begin(), deck.end(), [k](const DeckPanel& p, const DeckPanel& q) {
            return k == 0 ? p.a.z < q.a.z : p.a.x < q.a.x;
        });
        for (size_t i = 1; i < deck.size(); ++i) {
            const auto& earlier = deck[i - 1];
            const auto& later = deck[i];
            require(length(earlier.d - later.a) < .001 && length(earlier.c - later.b) < .001,
                    "traffic deck discontinuity");
        }
    }
}
void crossingTests(const std::vector<Landmark>& scene) {
    Vec3 s = bayChart({37.8140137, -122.477891}), n = bayChart({37.8255024, -122.4792339});
    auto mid = (s + n) * .5, axis = unit(n - s);
    auto lane = mid + cross(axis, {0, 1, 0}) * 4.;
    require(std::abs(roadAt(scene, lane) - 77.65) < .1, "Golden Gate road at midspan");
    for (double distance : {-995., -795., -641., -210., 275., 641., 795., 995.})
        require(roadAt(scene, lane + axis * distance) > 70., "missing Golden Gate road");
    // Check the outer wheel tracks against the tower ledges. At each
    // tower the deck falls slightly toward the end of the side span.
    for (auto tower : {s, n})
        for (double offset : {-8.75, 8.75}) {
            auto p = tower + cross(axis, {0, 1, 0}) * offset + unit(tower - mid) * 8.;
            auto top = topAt(scene, p, [](const LandmarkVertex& v) { return v.y < 80.; });
            require(top <= roadAt(scene, p) + .04, "Golden Gate tower ledge obstructs outer lane");
        }
    require(roadAt(scene, bayChart({37.79819, -122.3778603})) > 70., "Bay Bridge centre anchorage");
    require(roadAt(scene, bayChart({37.7955882, -122.3806474})) > 70., "Bay Bridge western deck");
    require(roadAt(scene, {6880., 0, -2685.}) > 57., "Bay Bridge eastern roadway");
}
} // namespace
int main() {
    footprintTests();
    auto scene = landmarks();
    size_t triangles = 0, lights = 0, beacons = 0, strips = 0;
    for (auto& m : scene) {
        triangles += checkMesh(m);
        require(!m.name.empty(), "unnamed structure");
        for (const auto& f : m.lights) {
            ++lights;
            if (f.strip > 0) {
                require(m.name == "Bay Bridge" && !f.red && !f.wheel && f.strip < 90. &&
                            f.point.y > 45. && f.point.y + f.strip < 159.,
                        "misplaced Bay Bridge cable light");
                ++strips;
            }
            if (f.red)
                ++beacons;
            require(std::abs(f.point.x) < 12288 && std::abs(f.point.z) < 12288 && f.point.y > 0 &&
                        f.point.y < 600,
                    "light outside chart");
        }
    }
    require(strips > 150 && strips < 200, "west crossing light runs");
    require(lights > 600 && beacons > 8, "missing lamp fixtures");
    require(!scene.empty(), "no landmarks");
    silhouetteTests(scene);
    laneTests(scene);
    crossingTests(scene);
    std::cout << scene.size() << " groups, " << triangles << " triangles\n";
}
