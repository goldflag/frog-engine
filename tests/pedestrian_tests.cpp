#include "pedestrians.hpp"
#include "city_stream.hpp"
#include "tile_fixture.hpp"

#include <cstring>
#include <limits>
#include <numeric>

namespace {
using namespace test_tiles;
std::array<unsigned, pedestrianModelCount> triangles;

void validateModels() {
    auto models = pedestrianModels();
    require(models.size() == pedestrianModelCount, "pedestrian layout");
    for (unsigned i = 0; i < models.size(); ++i) {
        auto& m = models[i];
        unsigned limit[] = {6070, 1900, 500};
        triangles[i] = unsigned(m.indices.size() / 3);
        require(!m.name.empty() && triangles[i] > 300 && triangles[i] <= limit[i % 3] &&
                    m.indices.size() % 3 == 0,
                "pedestrian mesh budget");
        bool face = false, canopy = false, feet[2]{};
        for (auto v : m.vertices) {
            require(std::isfinite(v.x + v.y + v.z + v.u + v.v) &&
                        std::abs(length({v.nx, v.ny, v.nz}) - 1) < .0001,
                    "bad vertex or smooth normal");
            unsigned joint = v.material & 255u, kind = v.material >> 8;
            require(joint <= 11 && kind <= 10 && (v.color & 255) <= 10, "invalid joint or textile");
            if (kind == 1) {
                face = true;
                require(v.y >= 1.50f && v.y < 1.74f, "facial proportions");
            }
            if (joint == 5 || joint == 6)
                feet[joint - 5] |= v.y <= .003f;
            canopy |= joint == 11 && kind == 6;
        }
        require(face && feet[0] && feet[1] && canopy == (i >= 12), "missing face, shoes or canopy");
        for (size_t k = 0; k < m.indices.size(); k += 3) {
            Vec3 p[3], n{};
            for (int j = 0; j < 3; ++j) {
                auto v = m.vertices.at(m.indices[k + j]);
                p[j] = {v.x, v.y, v.z};
                n = n + Vec3{v.nx, v.ny, v.nz};
            }
            auto geometry = architecture::cross(p[1] - p[0], p[2] - p[0]);
            require(length(geometry) > 1.e-8 && dot(geometry, n) > 0, "collapsed or inverted triangle");
        }
    }
}

struct Grade : HeightLayer {
    double sample(Geo p, double, double) const override {
        return 28. + (40.7581 - p.lat) * rad * radius * .043;
    }
};
struct Crowd {
    Pedestrians life;
    PedestrianCounts counts;
    std::vector<Pedestrian> people;
    void check() const {
        require(people.size() <= maxPedestrians &&
                    std::accumulate(counts.begin(), counts.end(), 0u) == people.size(),
                "instance cap or layout");
        size_t pos = 0;
        unsigned cost = 0;
        for (unsigned i = 0; i < counts.size(); ++i) {
            cost += counts[i] * triangles[i];
            for (unsigned j = 0; j < counts[i]; ++j, ++pos) {
                auto& p = people[pos];
                auto flags = p.fabric[0] >> 24;
                require((i >= 12) == bool(flags & 16u) && (i / 3 % 4) == (flags >> 6), "wrong outfit group");
                require(std::isfinite(p.root.x + p.root.y + p.root.z + p.body.x + p.body.y + p.trunk.x +
                                      p.motion.w) &&
                            p.root.w > .88 && p.root.w < 1.1 && p.motion.w >= 0 && p.motion.w <= 1,
                        "invalid stature, location or opacity");
                for (auto pair : {p.leftLeg, p.rightLeg, p.leftArm, p.rightArm, p.feet})
                    require(std::abs(std::hypot(pair.x, pair.y) - 1) < .0001 &&
                                std::abs(std::hypot(pair.z, pair.w) - 1) < .0001,
                            "non-rigid joint");
                for (size_t k = 0; k < pos; ++k) {
                    auto q = people[k].root;
                    float x = p.root.x - q.x, z = p.root.z - q.z;
                    require(x * x + z * z > .90f * .90f, "walkers overlapping");
                }
            }
        }
        require(cost < 300000, "combined pedestrian triangle budget");
    }
};

// In-memory z14 tile. It has a second street crossing the first, an
// obstruction extending through one sidewalk, water, and a sloped datum.
struct FixturePage : Crowd {
    Grade grade;
    Terrain terrain{{}, {}, {}, &grade};
    CityEntry entry{};
    CityMap map{};
    Frame frame = frameOf({position(40.7581, -73.9855, 29.76), 0, 0, 63 * rad}, 1440, 900, 0, 13, 1, 0);
    FixturePage() {
        entry.tile = std::make_unique<VectorTile>();
        auto& tile = *entry.tile;
        tile.key = entry.key = {14, 4824, 6157};
        tile.origin = {40.7581, -73.9855};
        tile.span = 1536;
        tile.ground.resize(4 * 512 * 512);
        for (int z = 242; z <= 244; ++z)
            for (int x = 0; x < 512; ++x)
                tile.ground[4 * (z * 512 + x) + 1] = 255;
        auto block = [&](float x, float z, float w, float d) {
            tile.buildings.push_back({{x, 25, z, 35}, {1, 0, w, d}, uint32_t(tile.points.size()), 4});
            tile.points.insert(tile.points.end(),
                               {{x - w, z - d}, {x + w, z - d}, {x + w, z + d}, {x - w, z + d}});
        };
        block(14, -87, 7, 11);
        for (int i = 0; i < 1500; ++i)
            block(190 + (i % 45) * 12, 190 + (i / 45) * 12, 4, 4);
        auto point = [](float x, float z) {
            auto pack = [](float x) { return uint32_t(std::round(x * (32768.f / 1536.f) + 24576.f)); };
            return pack(x) | (pack(z) << 16);
        };
        tile.streets = {{point(0, -247), point(0, 188), 1280, 245},
                        {point(-263, -60), point(227, -60), 1160, 442}};
        tile.trees.push_back({{-8.2f, -18}, 42});
        map.transform[0] = {0, 0, 1, 1};
        frame.site = {0, 0, frame.grid.z, 4};
        frame.stream.w = 1;
    }
    void run(float t) {
        frame.forwardTime.w = t;
        life.sample(std::span(&entry, 1), map, frame, terrain, people, counts);
        check();
    }
};
void routes() {
    FixturePage c;
    c.run(0);
    auto initial = c.people;
    require(initial.size() > 30 && std::accumulate(c.counts.begin() + 12, c.counts.end(), 0u) == 0,
            "missing dry sidewalk walkers");
    for (int t = -10; t <= 120; ++t) {
        c.run(t * .43f);
        for (auto& p : c.people) {
            auto [x, y, z, size] = p.root;
            require(std::abs(y - (28 + z * .043)) < .002, "lost terrain datum");
            require(std::abs(x) > 7.5 && std::abs(z + 60) > 6.9, "walker in traffic");
            require(std::abs(x - 14) > 7.55 || std::abs(z + 87) > 11.55, "walker in building");
            require(z < -42 || z > -33, "walker in water");
            require(std::hypot(x + 8.2f, z + 18) > 1, "tree conflict");
        }
    }
    c.run(-17257);
    c.run(0);
    require(c.people.size() == initial.size() &&
                !std::memcmp(c.people.data(), initial.data(), initial.size() * sizeof(Pedestrian)),
            "pedestrians depend on clock history");
    c.map.transform[0].x = c.frame.site.x = 1497;
    c.map.transform[0].y = c.frame.site.y = -746;
    c.run(0);
    require(c.people.size() == initial.size(), "chart rebase lost people");
    for (size_t i = 0; i < initial.size(); ++i) {
        auto& a = initial[i];
        auto& b = c.people[i];
        require(std::abs(b.root.x - a.root.x - 1497) < .001 && std::abs(b.root.z - a.root.z + 746) < .001 &&
                    a.root.y == b.root.y && a.fabric == b.fabric,
                "chart changed identity");
    }
    c.frame.wind.z = .65f;
    c.run(0);
    auto rain = std::accumulate(c.counts.begin() + 12, c.counts.end(), 0u);
    require(rain > 10 && rain < initial.size() && c.people.size() == initial.size(), "rain response");
    c.frame.site.w = 1;
    c.run(0);
    require(c.people.empty(), "wrong chart");
    c.frame.site.w = 4;
    c.frame.camera = position(40.7581, -73.9855, 400);
    c.run(0);
    require(c.people.empty(), "crowd visible from high altitude");
}

void parkWalks() {
    FixturePage scene;
    auto& tile = *scene.entry.tile;
    auto through = tile.streets[0];
    through.traits = 210;
    auto lifted = through;
    lifted.a += 512;
    lifted.b += 512;
    lifted.traits |= 4096;
    tile.streets = {through, lifted};
    for (int i = 0; i < 17; i++) {
        scene.run(i * .38f);
        require(!scene.people.empty(), "empty mapped footway");
        for (auto& p : scene.people) {
            require(std::abs(p.root.x) < 1.05f, "outside ground footway or on raised path");
            require(p.root.z < -42 || p.root.z > -33, "park walker in water");
        }
    }
}

// Reconstruct the actual contact used in pedestrian.vert. During flat
// stance the support ankle should stay still as the torso moves over it.
void gait() {
    FixturePage c;
    c.terrain = {};
    c.frame.camera = position(40.7581, -73.9855, 1.76);
    c.frame.eye.y = 1.76;
    constexpr float dt = 1.f / 64;
    c.run(0);
    auto first = c.people;
    c.run(dt);
    int planted = 0, waiting = 0;
    for (auto& a : first)
        for (auto& b : c.people) {
            if (a.fabric != b.fabric || a.detail != b.detail || a.root.w != b.root.w)
                continue;
            float dx = b.root.x - a.root.x, dz = b.root.z - a.root.z;
            float speed = std::hypot(dx, dz) / dt;
            require(speed < 1.85, "teleported walker");
            if (speed < .001) {
                ++waiting;
                continue;
            }
            if (std::hypot(a.body.x - b.body.x, a.body.y - b.body.y) > .001 || speed < .9)
                continue;
            for (bool left : {true, false}) {
                if (std::abs(left ? a.feet.y : a.feet.w) > .001 ||
                    std::abs(left ? b.feet.y : b.feet.w) > .001)
                    continue;
                auto ankle = [&](const Pedestrian& p) {
                    auto leg = left ? p.leftLeg : p.rightLeg;
                    float z = (-.435f * leg.y - .419f * leg.w) * p.root.w;
                    return Vec3{p.root.x - z * p.body.y, p.trunk.x - .435 * leg.x - .419 * leg.z,
                                p.root.z + z * p.body.x};
                };
                auto u = ankle(a), v = ankle(b);
                require(std::abs(u.y - .082) < .001 && length(v - u) < .0006, "planted shoe sliding");
                ++planted;
            }
        }
    require(planted > 10 && waiting > 0, "no support phase or curbside waits");
}

void city(const fs::path& data, Geo eye, double yaw) {
    auto mt = mercator(eye, 14);
    TileKey key{14, int(mt.x), int(mt.y)};
    auto root = data / "vectors";
    if (!fs::exists(path(root, key).replace_extension(".city")))
        return;
    Camera cam{position(eye.lat, eye.lon, 1.75), yaw * rad, 4 * rad, 58 * rad};
    CityStream stream({}, false, root, 0, {}, false);
    waitFor(
        [&] {
            stream.tick(cam, .02, true);
            stream.submitted();
            for (auto& e : stream.entries())
                if (e.tile && e.key == key)
                    return true;
            return false;
        },
        "starter page unavailable", 8s);
    auto frame = frameOf(cam, 1440, 900, 0, 13, 1, 0);
    CityMap map{};
    require(stream.map(frame, map), "missing scene map");
    frame.stream.w = 1;
    frame.wind.z = .60f;
    Crowd crowd;
    size_t close = 0;
    for (int k = 0; k < 32; ++k) {
        frame.forwardTime.w = k * 1.13f;
        crowd.life.sample(stream, map, frame, {}, crowd.people, crowd.counts);
        crowd.check();
        for (auto& p : crowd.people)
            if (std::hypot(p.root.x - frame.site.x, p.root.z - frame.site.y) < 33)
                ++close;
    }
    require(close > 10, "starter chart has no nearby walkers");
}
} // namespace

int main(int argc, char** argv) {
    try {
        validateModels();
        routes();
        parkWalks();
        gait();
        if (argc > 1) {
            city(argv[1], {40.7581, -73.9855}, 23);
            city(argv[1], {51.512015, -.139675}, 158);
            city(argv[1], {48.8731, 2.33234}, 285);
            city(argv[1], {35.6595, 139.7005}, 310);
            city(argv[1], {40.77375,-73.97105}, 345);
        }
        std::cout << "Pedestrian meshes, planted gait, footways, weather and rendering budgets passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Pedestrian test: " << e.what() << '\n';
        return 1;
    }
}
