#include "street_life.hpp"
#include "street_lights.hpp"
#include "city_stream.hpp"
#include "mesh_builder.hpp"
#include "tile_fixture.hpp"

#include <cstring>
#include <string>

namespace {
using namespace test_tiles;
constexpr unsigned first = 21; // allow unrelated models between the two fleets

// A small transportation tile without any internet or starter dependency.
// The vertical street changes feature ID halfway down. Its intersection
// with the other road is in the middle of an edge, not a shared endpoint.
struct Scene {
    Bytes data;
    static void var(Bytes& b, uint32_t n) {
        while (n >= 128) {
            b.push_back(uint8_t(n | 128));
            n >>= 7;
        }
        b.push_back(uint8_t(n));
    }
    static void block(Bytes& b, uint8_t field, const Bytes& bytes) {
        b.push_back(field * 8 + 2);
        var(b, uint32_t(bytes.size()));
        b.insert(b.end(), bytes.begin(), bytes.end());
    }
    static void text(Bytes& b, uint8_t field, std::string_view t) {
        block(b, field, Bytes(t.begin(), t.end()));
    }
    void line(int id, std::string_view kind, int x, int y, int dx, int dy, bool oneWay = false) {
        Bytes layer, geometry{9}, value, feature{8, uint8_t(id)};
        text(layer, 1, "transportation");
        text(layer, 3, "class");
        text(value, 1, kind);
        block(layer, 4, value);
        if (oneWay) {
            text(layer, 3, "oneway");
            block(layer, 4, {56, 1});
        }
        block(feature, 2, oneWay ? Bytes{0, 0, 1, 1} : Bytes{0, 0});
        var(geometry, 2 * x);
        var(geometry, 2 * y);
        geometry.push_back(10);
        var(geometry, 2 * dx);
        var(geometry, 2 * dy);
        feature.insert(feature.end(), {24, 2});
        block(feature, 4, geometry);
        block(layer, 2, feature);
        layer.insert(layer.end(), {120, 2});
        block(data, 3, layer);
    }
    void save(const fs::path& root, TileKey k) {
        Bytes bytes{'F', 'V', '0', '1'};
        uint32_t checksum = 2166136261u;
        for (auto c : data)
            checksum = (checksum ^ c) * 16777619u;
        for (auto field : {uint32_t(k.z), uint32_t(k.x), uint32_t(k.y), uint32_t(data.size()), 0u, checksum})
            for (int i = 0; i < 4; ++i)
                bytes.push_back(uint8_t(field >> (i * 8)));
        bytes.insert(bytes.end(), data.begin(), data.end());
        write(path(root, k).replace_extension(".city"), bytes);
    }
};

struct Fleet {
    std::vector<Landmark> models = vehicles(), more = streetModels();
    const Landmark& operator[](uint32_t k) const { return k >= first ? more.at(k - first) : models.at(k); }
    // Vehicle glass, lamps and wheel faces use a different vertex layout
    // from ordinary buildings. Check what the shader and light grid read.
    static void coachwork(const Landmark& m) {
        bool bus = m.name.starts_with("City bus") || m.name == "London double-decker";
        bool left = m.name == "London double-decker" || m.name == "City bus with left doors";
        require(m.indices.size() / 3 <= (bus ? 2750 : 2304), "model exceeds its triangle allowance");
        std::array<double, 2> axles{};
        unsigned wheels = 0, plates = 0, lamps = 0;
        bool doors = false, curved = false;
        for (const auto& v : m.vertices) {
            unsigned part = v.color >> 25;
            if (v.material == 26) {
                axles[0] = -std::abs(v.z) * (v.color & 255u) / 255.;
                axles[1] = std::abs(v.z) * ((v.color >> 8) & 255u) / 255.;
            }
            if (v.material == 25 || v.material == 31 || ((v.material == 5 || v.material == 6) && part)) {
                require(v.u >= 0 && v.u <= 1 && v.v >= 0 && v.v <= 1, "invalid glazing or lens aperture");
                if (v.material == 25 && part == 9) {
                    require((v.x < 0) == left, "passenger doors on the traffic side");
                    doors = true;
                }
                if (v.material == 31 && part)
                    plates |= v.z < 0 ? 1 : 2;
                if ((v.material == 5 || v.material == 6) && part)
                    lamps |= 1u << ((v.x > 0) + 2 * (v.z > 0));
            }
            if (v.material == 27) {
                require(std::abs(length({v.nx, v.ny, v.nz}) - 1.) < 1.e-4, "invalid pressed-panel normal");
                curved |= std::abs(v.nx * v.ny * v.nz) > .002;
            }
        }
        for (const auto& v : m.vertices) {
            if (v.material != 29 || std::hypot(v.u, v.v) > .0001)
                continue;
            require(std::abs(v.z - axles[v.z > 0]) < .016, "tyre occlusion misses its axle");
            wheels |= 1u << ((v.x > 0) + 2 * (v.z > 0));
        }
        require(wheels == 15 && lamps == 15 && plates == 3 && doors == bus && curved,
                "missing wheel, lamp, plate, door or curved shell");
    }
    void parkedLights() const {
        StreetLighting lighting;
        lighting.addModel(more.front(), true);
        auto grid = std::make_unique<StreetLightGrid>();
        Frame f{};
        f.site.w = 4;
        f.sun.y = -.2f;
        f.camera = position(40.7581, -73.9855, 3.);
        std::array<Vehicle, 1> car{{{0, 0, -12, 0, 0, 0xffb500, 0}}};
        lighting.sample(*grid, f, {}, {}, car, {});
        require(grid->bounds.w == 1 && grid->lamps[0].beam.z == 1 && grid->lamps[3].beam.z == 2,
                "missing traffic lights from lens meshes");
        car[0].color |= parkedCar;
        lighting.sample(*grid, f, {}, {}, car, {});
        require(grid->bounds.w == 0, "parked car projecting headlights");
    }
    void validate() const {
        require(models.size() == 8 && !more.empty(), "street fleet layout");
        require(!isStreetVehicle(13, first) && !isStreetVehicle(100, first), "other models are not cars");
        bool signal = false, shell = false, glass = false;
        for (unsigned i = 0; i < more.size(); ++i) {
            const auto& m = more[i];
            require(!m.name.empty() && !m.indices.empty() && !(m.indices.size() % 3), "invalid street mesh");
            if (isStreetVehicle(first + i, first)) {
                if (m.name == "Distant road traffic")
                    require(m.indices.size() / 3 <= 86, "excess geometry in a distant proxy");
                else
                    coachwork(m);
            }
            unsigned contact = 0;
            for (auto& v : m.vertices) {
                require(std::isfinite(v.x + v.y + v.z + v.nx + v.ny + v.nz + v.u + v.v),
                        "non-finite street vertex");
                require(std::abs(v.x) < 5 && std::abs(v.z) < (v.material == 26 ? 8 : 6) && v.y > -.25 &&
                            v.y < 10,
                        "invalid dimensions");
                signal |= v.material == 23;
                shell |= v.material == 24;
                glass |= v.material == 25;
                if (v.material == 26) {
                    ++contact;
                    require(std::abs(v.u) == 1 && std::abs(v.v) == 1 && v.y < .1, "bad contact footprint");
                }
            }
            auto kind = street::Kind(street::Taxi + i);
            if (kind >= street::ManhattanHydrant) {
                require(m.indices.size() / 3 <= street::dimensions(kind).triangles, "under-budgeted fixture");
                require(!isStreetVehicle(first + i, first) &&
                            contact == (kind >= street::ParisPosts ? 12u : 4u),
                        "fixture contact");
                for (auto& v : m.vertices)
                    if (v.material == 26)
                        require(v.color == 65536u, "street fixture has a vehicle contact");
            } else {
                require(contact == (isStreetVehicle(first + i, first) ? 4u : 0u),
                        "wrong model classification");
            }
            for (size_t j = 0; j < m.indices.size(); j += 3) {
                auto pt = [&](int k) {
                    auto& v = m.vertices.at(m.indices[j + k]);
                    return Vec3{v.x, v.y, v.z};
                };
                Vec3 n = unit(architecture::cross(pt(1) - pt(0), pt(2) - pt(0)));
                for (int k = 0; k < 3; ++k) {
                    auto& v = m.vertices[m.indices[j + k]];
                    // Circular tubes use a shared normal at the rim.
                    require(dot(n, {v.nx, v.ny, v.nz}) > .79, "inverted face or degenerate triangle");
                }
            }
        }
        require(signal && shell && glass, "missing vehicle finishes");
    }
    void budget(std::span<const Vehicle> out) const {
        size_t n = 0;
        for (auto v : out) {
            n += (*this)[v.model].indices.size() / 3;
            require(std::isfinite(v.x + v.z + v.y + v.yaw + v.pitch), "non-finite pose");
        }
        require(n <= 350000 && out.size() <= 1500, "street instance or triangle budget exceeded");
    }
};

struct Ramp : HeightLayer {
    double latitude = 0;
    double sample(Geo at, double, double) const override {
        return 46. + (latitude - at.lat) * (radius * rad * .052);
    }
};
struct View {
    CityStream stream;
    CityMap map{};
    Frame frame;
    StreetLife life;
    Terrain terrain;
    std::vector<Vehicle> out;
    View(Camera cam, Terrain t, const fs::path& root, unsigned count = 1)
        : stream({}, false, root, 0, t, false), frame(frameOf(cam, 1440, 900, 0, 13, 1, 0)), terrain(t) {
        waitFor(
            [&] {
                stream.tick(cam, .01, true);
                stream.submitted();
                return stream.stats().resident >= count;
            },
            "street test chart did not load", 8s);
        require(stream.map(frame, map) && frame.site.w == 4, "active streamed city");
    }
    void run(float t) {
        frame.forwardTime.w = t;
        out.clear();
        out.push_back({1, 2, 3, 4, 5, 6, 13});
        life.sample(stream, map, frame, terrain, first, out);
        require(out.front().model == 13 && out.front().x == 1, "traffic overwrote existing ferries");
        out.erase(out.begin());
    }
};

void straight(const Fleet& fleet, TileKey key, bool left) {
    Scratch seed;
    Scene roads;
    roads.line(1, "primary", 2048, 64, 0, 1984);
    roads.line(2, "primary", 2048, 2048, 0, 1984);
    // The other line classes are visible on the pavement but aren't roads.
    roads.line(3, "rail", 2110, 0, 0, 4096);
    roads.line(4, "service", 1910, 0, 0, 4096);
    roads.save(seed.path, key);
    auto g = decodeVectorTile(key, roads.data).origin;
    Ramp ground;
    ground.latitude = g.lat;
    Terrain terrain{{}, {}, {}, &ground};
    View v({position(g.lat, g.lon, 71.), 0, -.32, 63 * rad}, terrain, seed.path);
    v.run(0);
    auto initial = v.out;
    require(initial.size() > 8, "two-way moving traffic");
    fleet.budget(initial);
    bool north = false, south = false;
    for (auto q : initial) {
        require(isStreetVehicle(q.model, first), "unexpected track or fixture");
        double dx = q.x - v.frame.site.x, dz = q.z - v.frame.site.y;
        bool headingNorth = std::cos(q.yaw) > 0;
        north |= headingNorth;
        south |= !headingNorth;
        require(bool(q.color & rightHandDrive) == left, "driver on wrong side");
        require((dx > 0) == (headingNorth != left), "wrong side of road");
        require(std::min(std::abs(std::abs(dx) - 1.6), std::abs(std::abs(dx) - 4.8)) < .02,
                "missed paint centre");
        require(std::abs(q.y - (46 + dz * .052)) < .003, "contact above MSL");
        if (std::abs(dz) < 134)
            require(std::abs(std::tan(q.pitch) - (headingNorth ? -.052 : .052)) < 1.e-4,
                    "wheel pitch on a grade");
    }
    require(north && south, "missing opposing lane");
    v.run(.02f);
    unsigned aligned = 0;
    for (auto a : initial)
        for (auto b : v.out)
            if (a.model == b.model && a.color == b.color && std::abs(a.x - b.x) < .01 &&
                std::abs(a.z - b.z) < .35) {
                require((a.z - b.z) * std::cos(a.yaw) > .11, "wrong way or motion stalled");
                ++aligned;
            }
    require(aligned >= 6, "discontinuous vehicle clock");
    v.run(-1224.1f);
    v.run(1401.3f);
    v.run(0);
    require(v.out.size() == initial.size() &&
                !std::memcmp(initial.data(), v.out.data(), initial.size() * sizeof(Vehicle)),
            "non-deterministic replay");
    v.frame.site.x += 1784;
    v.frame.site.y -= 2591;
    for (auto& t : v.map.transform) {
        t.x += 1784;
        t.y -= 2591;
    }
    v.run(0);
    require(v.out.size() == initial.size(), "lost vehicles on chart rebase");
    for (size_t i = 0; i < initial.size(); ++i) {
        auto q = v.out[i], p = initial[i];
        require(std::abs(q.x - p.x - 1784) < .002 && std::abs(q.z - p.z + 2591) < .002 &&
                    std::abs(q.y - p.y) < .001 && q.model == p.model && q.color == p.color,
                "rebase changed vehicle");
    }
    v.frame.site.w = 1;
    v.run(0);
    require(v.out.empty(), "wrong chart");
    v.frame.site.w = 4;
    v.frame.camera = position(g.lat, g.lon, 4599);
    v.run(0);
    require(v.out.empty(), "traffic visible from space");
}

struct Body {
    Vec3 base, front, side;
    double halfLength, halfWidth;
    double reach(Vec3 axis) const {
        return halfLength * std::abs(dot(axis, front)) + halfWidth * std::abs(dot(axis, side));
    }
    bool overlap(const Body& b) const {
        for (auto axis : {front, side, b.front, b.side})
            if (std::abs(dot(base - b.base, axis)) > reach(axis) + b.reach(axis))
                return false;
        return true;
    }
};
Body vehicleBody(Vehicle v, const Landmark& m) {
    double x = 0, z = 0;
    for (auto p : m.vertices) {
        if (p.material == 26 || p.y > 1.06)
            continue;
        x = std::max(x, std::abs(double(p.x)));
        z = std::max(z, std::abs(double(p.z)));
    }
    return {
        {v.x, 0, v.z}, {std::sin(v.yaw), 0, -std::cos(v.yaw)}, {std::cos(v.yaw), 0, std::sin(v.yaw)}, z, x};
}

// The southbound lane continues beyond the point where northbound
// traffic ceases to be legal. Verify both the direction and the identity
// of a car crossing the boundary on consecutive frames.
void split(const Fleet& fleet) {
    Scratch seed;
    Scene scene;
    TileKey k{14, 4824, 6157};
    scene.line(1, "tertiary", 2048, 256, 0, 1792);
    scene.line(2, "tertiary", 2048, 2048, 0, 1792, true);
    scene.save(seed.path, k);
    auto g = decodeVectorTile(k, scene.data).origin;
    View v({position(g.lat, g.lon, 30), 0, -1.55, 80 * rad}, {}, seed.path);
    unsigned joined = 0, opposite = 0;
    std::vector<Vehicle> before;
    for (int tick = 0; tick < 180; ++tick) {
        v.run(.1f * tick);
        fleet.budget(v.out);
        for (auto q : v.out) {
            if (!isStreetVehicle(q.model, first))
                continue;
            if (std::cos(q.yaw) > 0) {
                require(q.z <= v.frame.site.y, "reverse traffic past one-way sign");
                ++opposite;
            }
            if (q.z < v.frame.site.y || q.z > v.frame.site.y + 1.1)
                continue;
            for (auto p : before)
                if (p.model == q.model && p.color == q.color && p.z < v.frame.site.y && q.z - p.z < 1.1 &&
                    std::abs(p.x - q.x) < .01)
                    ++joined;
        }
        before = v.out;
    }
    require(joined > 0 && opposite > 0, "two-way collector did not continue");
}

void junction(const Fleet& fleet) {
    Scratch seed;
    Scene scene;
    TileKey k{14, 4824, 6157};
    scene.line(1, "secondary", 2048, 512, 0, 1400, true);
    scene.line(2, "secondary", 2048, 1912, 0, 1672, true);
    scene.line(3, "secondary", 512, 2048, 3072, 0);
    scene.save(seed.path, k);
    auto g = decodeVectorTile(k, scene.data).origin;
    View v({position(g.lat, g.lon, 37), 0, -1.55, 91 * rad}, {}, seed.path);
    unsigned stopped = 0, flow = 0, lights = 0;
    for (int j = 0; j <= 240; ++j) {
        v.run(j * .25f);
        fleet.budget(v.out);
        std::vector<Body> bodies;
        for (auto car : v.out) {
            double x = car.x - v.frame.site.x, z = car.z - v.frame.site.y;
            if (std::max(std::abs(x), std::abs(z)) > 65)
                continue;
            bool vertical = std::abs(std::cos(car.yaw)) > .9;
            if (!isStreetVehicle(car.model, first)) {
                auto name = fleet[car.model].name;
                if (name.starts_with("Traffic signal") && j % 60 == 0) {
                    bool green = vertical == (j % 120 == 0);
                    require(green == name.ends_with("go"), "crossing lights do not alternate");
                    ++lights;
                }
                continue;
            }
            require(!vertical || std::cos(car.yaw) < -.99, "one-way street reversed");
            double lateral = std::abs(vertical ? x : z);
            require(std::min(std::abs(lateral - 1.45), std::abs(lateral - 4.35)) < .025,
                    "car outside its lane");
            auto body = vehicleBody(car, fleet[car.model]);
            for (auto& other : bodies)
                require(!body.overlap(other), "vehicles overlap at a crossing");
            bodies.push_back(body);
            if (vertical && std::abs(z) < 4)
                ++flow;
            if (vertical && j % 120 == 60 && z < -16 && z > -23)
                ++stopped;
        }
    }
    require(stopped >= 4 && flow >= 6 && lights >= 6, "missing signal cycle, queue or moving traffic");
}

void realChart(const Fleet& fleet, const fs::path& data, Geo eye, double yaw, std::string_view expected) {
    auto mt = mercator(eye, 14);
    auto root = data / "vectors";
    TileKey key{14, int(mt.x), int(mt.y)};
    if (!fs::exists(path(root, key).replace_extension(".city")))
        return;
    Camera cam{position(eye.lat, eye.lon, 2), yaw * rad, 5 * rad, 63 * rad};
    View v(cam, {}, root);
    // The central tile is the only one needed. A reader can return another
    // page first when the camera is just west of a boundary.
    waitFor(
        [&] {
            for (auto& slot : v.stream.entries())
                if (slot.tile && slot.key == key)
                    return true;
            v.stream.tick(cam, .01, true);
            v.stream.submitted();
            return false;
        },
        "central city tile unavailable");
    v.map = {};
    require(v.stream.map(v.frame, v.map), "remap local fixture");
    unsigned nearby = 0, special = 0;
    for (int t = -3; t <= 33; ++t) {
        v.run(float(t));
        fleet.budget(v.out);
        for (auto car : v.out) {
            if (!isStreetVehicle(car.model, first))
                continue;
            auto& mesh = fleet[car.model];
            double x = car.x - v.frame.site.x, z = car.z - v.frame.site.y;
            if (std::hypot(x, z) > 155)
                continue;
            auto location = Geo{eye.lat - z / (radius * rad), eye.lon + x / (v.frame.site.z * rad)};
            auto q = mercator(location, 14);
            if (int(q.x) != key.x || int(q.y) != key.y)
                continue;
            auto slot = v.map.grid[(key.y & 7) * 8 + (key.x & 7)];
            auto& tile = *v.stream.entries()[slot - 1].tile;
            auto i = int((q.y - key.y) * 512) * 512 + int((q.x - key.x) * 512);
            require(tile.ground[4 * i + 1] < 32 && (tile.surface[i] >> 21) == 0,
                    "vehicle on water or a wall");
            auto road = tile.surface[i] & 65535u;
            require(road && tile.ground[4 * i] > 0, "no mapped road underneath");
            ++nearby;
            if (!expected.empty() && mesh.name == expected)
                ++special;
        }
    }
    require(nearby > 40 && (expected.empty() || special), "missing city or regional vehicle");
    std::cout << eye.lat << ", " << eye.lon << " checked " << nearby << " road positions, " << special
              << " special vehicles\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        Fleet fleet;
        fleet.validate();
        fleet.parkedLights();
        straight(fleet, {14, 4824, 6157}, false);
        straight(fleet, {14, 8185, 5447}, true);
        junction(fleet);
        split(fleet);
        if (argc > 1) {
            realChart(fleet, argv[1], {40.7581, -73.9855}, 23, "Metered taxi");
            realChart(fleet, argv[1], {51.5115, -.13915}, 332, "London double-decker");
            realChart(fleet, argv[1], {48.8731, 2.33234}, 285, "");
            realChart(fleet, argv[1], {35.65951, 139.70042}, 121, "");
        }
        std::cout << "Street fleet, traffic, grade, lane, signal, chart and budget checks passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "Street traffic: " << e.what() << '\n';
        return 1;
    }
}
