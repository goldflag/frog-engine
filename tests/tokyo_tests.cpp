#include "city_stream.hpp"
#include "picking.hpp"
#include "pedestrians.hpp"
#include "street_lights.hpp"
#include "tile_fixture.hpp"
#include "shibuya.hpp"
#include "tokyo.hpp"
#include "world_flight.hpp"

#include <algorithm>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace frog;

void require(bool ok, std::string_view site, std::string_view message) {
    if (!ok)
        throw std::runtime_error(std::string(site) + " " + std::string(message));
}

const Sight& find(std::string_view label) {
    auto all = cityLandmarks();
    auto it = std::find_if(all.begin(), all.end(), [&](auto& s) { return s.name == label; });
    require(it != all.end(), label, "missing registry entry");
    return *it;
}

size_t geometry(const Sight& site) {
    auto model = makeLandmark(site);
    require(find(site.name).build == site.build && site.city == "Tokyo", site.name, "registry");
    double lo = 1e6, hi = -1e6;
    for (auto v : model.vertices) {
        require(std::isfinite(v.x + v.y + v.z + v.u + v.v) &&
                    std::abs(length({v.nx, v.ny, v.nz}) - 1.) < .001,
                site.name, "invalid vertex");
        if (v.material == architecture::displayBoard) {
            unsigned w = v.color & 4095u, h = (v.color >> 12u) & 4095u;
            require(w > 25 && h > 25 && std::max(std::abs(v.u), std::abs(v.v)) < 1.0001f, site.name,
                    "display extent or UV");
        } else
            require(v.material <= architecture::litOffice, site.name, "material");
        lo = std::min(lo, double(v.y));
        hi = std::max(hi, double(v.y));
    }
    require(!model.indices.empty() && model.indices.size() % 3 == 0, site.name, "missing triangle");
    require(lo < 0. && std::abs(hi - site.at.alt) < 1.5, site.name, "base and height");
    auto& index = model.indices;
    for (size_t i = 0; i < index.size(); i += 3) {
        auto vertex = [&](size_t j) { return model.vertices.at(index[i + j]); };
        auto p = [&](size_t j) {
            auto v = vertex(j);
            return Vec3{v.x, v.y, v.z};
        };
        auto n = architecture::cross(p(1) - p(0), p(2) - p(0));
        auto area = length(n);
        for (int j = 0; j < 3; ++j) {
            auto v = vertex(j);
            require(area > 1e-7 && dot(n, {v.nx, v.ny, v.nz}) > .39 * area, site.name,
                    "winding or degenerate triangle");
        }
    }
    return index.size() / 3;
}

double height(std::string_view label, double x = 0., double z = 0.) {
    auto& site = find(label);
    auto frame = tangent(site.at);
    double t = site.angle * rad;
    Vec3 shift{x * std::cos(t) - z * std::sin(t), 760., z * std::cos(t) + x * std::sin(t)};
    auto hit = pickLandmark(site, {}, frame.up * radius + frame.world(shift), frame.up * (-1.));
    if (hit)
        require(hit->name == site.name, label, "pick returned wrong building");
    return hit ? 760. - hit->distance : 0.;
}

void profiles() {
    require(height("QFRONT") > 43. && height("QFRONT", 18., 14.) == 0., "QFRONT", "corner alignment");
    require(height("Shibuya Scramble Crossing") == 0. && height("Shibuya Scramble Crossing", -7., -21.) > 3.,
            "Shibuya", "canopy or open road");
    auto jp = "Azabudai Hills Mori JP Tower";
    require(height(jp) > 324. && height(jp, 33., 33.) < 310., jp, "open corner");
    require(height("Shibuya Hikarie") > 174., "Shibuya Hikarie", "measured elevation");
    require(height("Shibuya Scramble Square") > 219., "Shibuya", "observation roof");
    auto tree = "Tokyo Skytree";
    require(height(tree) > 633. && std::abs(height(tree, 22., 0.) - 356.) < 1., tree,
            "antenna and cantilevered deck");
    auto park = "Shinjuku Park Tower";
    require(height(park, 13., 38.) > 220. && height(park, -13., -42.) < 183. &&
                height(park, -13., -42.) > 165.,
            park, "stepped towers");
    require(height("Shinjuku Sumitomo Building") == 0., "Shinjuku", "open triangular shaft");
    require(height("Asahi Group Hall", 0., -6.) > 40., "Sumida", "gilded Flame");
    require(height("River Pier Azumabashi Life Tower") > 98., "Sumida", "roof house");
}

void fly() {
    for (int t = 0; t <= 1020; ++t) {
        auto camera = geographic(worldFlight(13, t * .1).camera.eye);
        for (auto& s : tokyoLandmarks()) {
            if (s.at.alt + 65. < camera.alt)
                continue;
            double x = (camera.lon - s.at.lon) * rad * radius * std::cos(s.at.lat * rad);
            double z = (s.at.lat - camera.lat) * rad * radius;
            if (std::hypot(x, z) > std::hypot(s.east, s.south) + 8.)
                continue;
            double c = std::cos(s.angle * rad), sn = std::sin(s.angle * rad);
            require(height(s.name, c * x + sn * z, c * z - sn * x) + 55. < camera.alt, s.name,
                    "scripted fly-through clearance");
        }
    }
}

void parcels() {
    for (auto& s : tokyoLandmarks()) {
        VectorTile tile;
        tile.origin = s.at;
        tile.span = 1985.;
        auto add = [&](float x, float z, float h) {
            Building b{};
            b.center = {x, h, z, 0};
            tile.buildings.push_back(b);
            tile.identities.push_back(tile.buildings.size());
        };
        add(0., 0., float(s.at.alt));
        add(0., 0., 1.1f);
        add(500., 500., 1.1f);
        replaceLandmarks(tile);
        require(tile.identities == std::vector<uint64_t>{2, 3} && tile.buildings.size() == 2, s.name,
                "replacement or neighbour preservation");
    }
    // The starter atlas splits the station's 230 m office tower in two,
    // with a narrow strip of unrelated retail beneath the upper floors.
    VectorTile station;
    station.origin = find("Shibuya Scramble Square").at;
    station.span = 1985.;
    for (Point p : {Point{-23.2f, 3.2f}, Point{17.f, -2.7f}, Point{73., 13.}}) {
        Building b{};
        b.center = {p.x, 230., p.z, 0};
        station.buildings.push_back(b);
        station.identities.push_back(station.buildings.size());
    }
    replaceLandmarks(station);
    require(station.identities == std::vector<uint64_t>{3}, "Shibuya", "both disjoint tower fragments");
}

void lights() {
    auto signs = tokyoDisplays();
    require(signs.size() >= 36, "Shibuya", "street illumination");
    for (auto b : signs) {
        require(b.landmark < cityLandmarks().size() && b.width > 0 && b.power > 0 && b.palette >= 0 &&
                    b.palette < 8 && std::abs(length(b.face) - 1.) < .01,
                "Shibuya", "visible emission");
    }
}

float squared(Point a, Point b) {
    float x = a.x - b.x, z = a.z - b.z;
    return x * x + z * z;
}

void movement() {
    using namespace shibuya;
    constexpr double dt = .1;
    double closest = 100.;
    auto previous = crossing(-dt);
    for (int i = 0; i <= 2800; i++) {
        double t = dt * i;
        auto group = crossing(t);
        require(group.count > 100 && group.count == previous.count, "Shibuya", "pedestrian cohort");
        for (size_t a = 0; a < group.count; a++) {
            auto p = group.people[a];
            require(p.id == previous.people[a].id &&
                        squared(p.position, previous.people[a].position) < .18f * .18f,
                    "Shibuya", "pedestrian continuity");
            if (p.moving > .001)
                require(!green(Arm::west, t) && !green(Arm::north, t), "Shibuya", "walkers on green");
            for (size_t b = a + 1; b < group.count; b++) {
                double d = squared(p.position, group.people[b].position);
                closest = std::min(closest, d);
            }
        }
        previous = group;
        require(!green(Arm::west, t) || !green(Arm::north, t), "Shibuya", "conflicting signals");
        for (auto head : heads) {
            auto arm = head.from;
            auto earlier = cars(arm, t - dt);
            auto now = cars(arm, t);
            for (auto car : now) {
                if (std::abs(car.distance) > 460.f)
                    continue;
                auto it = std::find_if(earlier.begin(), earlier.end(),
                                       [&](auto a) { return a.sequence == car.sequence; });
                require(it != earlier.end() && std::abs(car.distance - it->distance) < .90f &&
                            car.distance >= it->distance - .001f,
                        "Shibuya", "teleported car");
                if (car.distance > -24 && car.distance < 31)
                    require(green(arm, t), "Shibuya", "signal conflict");
                for (auto other : now)
                    if (car.sequence != other.sequence)
                        require(std::abs(car.distance - other.distance) > 7.8f, "Shibuya",
                                "rear-end collision");
            }
        }
    }
    require(closest > 1., "Shibuya", "crowd separation");
    std::printf("%zu walkers, %.3f m minimum spacing over two cycles\n", previous.count, std::sqrt(closest));
}
// Exercise an actual starter page when present. Release bundles can
// omit the atlas, so all mesh and analytic schedule tests above are
// independent of files, the network, and a Vulkan device.
void realStreet(const std::filesystem::path& data) {
    namespace fs = std::filesystem;
    using namespace shibuya;
    auto root = data / "vectors";
    if (!fs::exists(test_tiles::path(root, key).replace_extension(".city")))
        return;
    CityStream stream({}, false, root, 0, {}, false);
    Camera cam{position(junction.lat, junction.lon, 62), 0., -88. * rad, 104. * rad};
    auto f = frameOf(cam, 1440, 900, 0, 13, 1, 0);
    test_tiles::waitFor(
        [&] {
            stream.tick(cam, .01, true);
            stream.submitted();
            for (auto& entry : stream.entries())
                if (entry.key == key && entry.tile)
                    return true;
            return false;
        },
        "Shibuya starter page unavailable");
    CityMap map{};
    require(stream.map(f, map), "Shibuya", "tile visibility");
    auto& q = find("QFRONT");
    size_t pin = size_t(&q - cityLandmarks().data());
    require(map.landmarks[pin].w > .99f, "QFRONT", "mapped landmark");
    Pedestrians pedestrians;
    PedestrianCounts counts{};
    std::vector<Pedestrian> walkers;
    f.forwardTime.w = 14.f;
    pedestrians.sample(stream, map, f, {}, walkers, counts);
    require(walkers.size() > 100, "Shibuya", "walking phase in engine");

    StreetLife traffic;
    constexpr unsigned first = 21;
    std::vector<Vehicle> vehicles;
    // Project each vehicle pair onto both sets of local axes. During
    // signal changes the two approaches can bend in opposite directions.
    struct Box {
        Point p;
        float a, b, halfLength, halfWidth;
    };
    auto separation = [](Box x, Box y) {
        float c = std::abs(x.a * y.a + x.b * y.b), s = std::abs(x.a * y.b - x.b * y.a);
        float dx = x.p.x - y.p.x, dz = x.p.z - y.p.z;
        return std::max(std::abs(dx * x.a + dz * x.b) - x.halfLength - c * y.halfLength - s * y.halfWidth,
                        std::abs(dx * x.b - dz * x.a) - x.halfWidth - s * y.halfLength - c * y.halfWidth);
    };
    std::vector<Box> seen;
    float nearest = 1e5f, carGap = 1e5f;
    size_t nearby = 0;
    for (int i = 0; i < 280; ++i) {
        float t = .5f * i;
        auto people = crossing(t);
        f.forwardTime.w = t;
        vehicles.clear();
        seen.clear();
        traffic.sample(stream, map, f, {}, first, vehicles);
        for (auto v : vehicles) {
            if (!isStreetVehicle(v.model, first))
                continue;
            Point p{v.x - f.site.x, v.z - f.site.y};
            if (squared(p, {}) > 44 * 44)
                continue;
            auto kind =
                v.model < first ? street::Kind(v.model) : street::Kind(v.model - first + street::Taxi);
            auto dim = street::dimensions(kind);
            float a = std::sin(v.yaw), b = -std::cos(v.yaw);
            Box car{p, a, b, dim.length * .5f, dim.width * .5f};
            for (auto other : seen)
                carGap = std::min(carGap, std::max(separation(car, other), separation(other, car)));
            seen.push_back(car);
            for (size_t j = 0; j < people.count; ++j) {
                float x = people.people[j].position.x - p.x, z = people.people[j].position.z - p.z;
                float along = std::abs(x * a + z * b) - .5f * dim.length;
                float side = std::abs(z * a - x * b) - .5f * dim.width;
                nearest = std::min(nearest, std::max(along, side));
            }
            ++nearby;
        }
    }
    require(nearby > 150 && nearest > .74f, "Shibuya", "real traffic and pedestrian separation");
    require(carGap > .5f && carGap < 100.f, "Shibuya", "turning vehicle separation");
    f.sun.y = -.2f;
    auto grid = std::make_unique<StreetLightGrid>();
    StreetLighting lighting;
    lighting.sample(*grid, f, map, {}, {}, {});
    require(grid->bounds.w > 0., "Shibuya", "display lights absent from grid");
    std::printf("%zu nearby poses, %.3f m minimum pedestrian, %.3f m vehicle clearance\n", nearby, nearest,
                carGap);
}
} // namespace

int main(int argc, char** argv) {
    try {
        size_t triangles = 0;
        for (auto& s : tokyoLandmarks()) {
            auto n = geometry(s);
            std::printf("%7zu %.*s\n", n, int(s.name.size()), s.name.data());
            triangles += n;
        }
        require(triangles < 145000 && cityLandmarks().size() <= maxSights, "Tokyo", "geometry budget");
        profiles();
        fly();
        parcels();
        lights();
        movement();
        if (argc > 1)
            realStreet(argv[1]);
        std::printf("%zu Tokyo sites, %zu triangles, %zu sign lights\n", tokyoLandmarks().size(), triangles,
                    tokyoDisplays().size());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
