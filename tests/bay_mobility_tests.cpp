#include "bay_mobility.hpp"
#include "bay_fronts.hpp"
#include "bay_streets.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>

namespace {
using namespace frog;
using namespace frog::street;
namespace fs = std::filesystem;
constexpr uint32_t first = 19; // an unrelated model can separate the fleets
void check(bool ok, const char* problem) {
    if (!ok)
        throw std::runtime_error(problem);
}

template <class T> bool identical(const std::vector<T>& a, const std::vector<T>& b) {
    return a.size() == b.size() && (a.empty() || !std::memcmp(a.data(), b.data(), a.size() * sizeof(T)));
}

// A one-way loop with four T junctions and a split in the first block.
// All ids share one conservative bucket in the test map.
BayStreets network(bool closed = false) {
    std::vector<uint32_t> words(8);
    auto road = [&](int x, int z, int dx, int dz, bool one = true) {
        uint32_t width = one ? 50 : 40;
        words.insert(words.end(),
                     {uint32_t(x * 32), uint32_t(z * 32),
                      uint32_t(uint16_t(dx * 32)) | (uint32_t(uint16_t(dz * 32)) << 16),
                      width | (one ? 2u << 8 : 1u << 8) | (one ? 4096u : 0u) | (closed ? 8192u : 0u),
                      40u | (40u << 8) | (uint32_t(words.size()) << 16)});
    };
    road(-60, -60, 60, 0);
    road(0, -60, 60, 0);
    road(60, -60, 0, 120);
    road(60, 60, -120, 0);
    road(-60, 60, 0, -120);
    for (int x : {-60, 60})
        for (int z : {-60, 60})
            road(x, z, x / 2, z / 2, false);
    uint32_t dir = uint32_t(words.size()), n = (dir - 8) / 5, page = dir + 4096;
    uint32_t pool = page + 257, end = pool + n;
    words[0] = 0x31545342;
    words[1] = end;
    words[2] = n;
    words[3] = dir;
    words[4] = page;
    words[5] = pool;
    words[6] = 24;
    words[7] = 16;
    words.resize(page);
    words[dir + 32 * 64 + 32] = page;
    words.push_back(pool);
    words.resize(pool, end);
    for (uint32_t i = 0; i < n; ++i)
        words.push_back(i);
    return BayStreets(std::move(words));
}

struct Scene {
    std::vector<uint16_t> heights;
    Terrain terrain{};
    BayStreets streets;
    bay::RoadMap raster;
    BayMobility life;
    std::vector<Vehicle> cars;
    std::vector<Pedestrian> people;
    PedestrianCounts counts{};
    Frame frame{};

    void aim(Point eye, float agl, double yaw = 0, double pitch = -90.) {
        Geo g = fromBayChart({eye.x, 0, eye.z});
        double altitude = terrain.surface(g) + agl;
        frame = frameOf({position(g.lat, g.lon, altitude), yaw * rad, pitch * rad, 79 * rad}, 1440, 900, 0,
                        14, 1, 0);
    }
    void sample(float time) {
        frame.forwardTime.w = time;
        // An unrelated legacy vehicle must remain exactly where it was.
        cars = {{8000, 10, 8000, 0, 0, 0x445566, 8}};
        life.sample(streets, raster, frame, terrain, first, cars);
        check(cars.front().x == 8000 && cars.front().model == 8, "lost an existing pose");
        cars.erase(cars.begin());
        life.walkers(frame, terrain, people, counts);
        check(cars.size() <= instanceLimit && people.size() <= maxPedestrians, "instance budget");
        check(std::accumulate(counts.begin(), counts.end(), 0u) == people.size(), "walker packing");
    }
};

Kind kind(const Vehicle& v) {
    check(v.model < Taxi || (v.model >= first && v.model < first + End - Taxi), "invalid model");
    return Kind(v.model < Taxi ? v.model : v.model - first + Taxi);
}

void synthetic() {
    Scene s;
    s.streets = network();
    // The flat exterior of this test raster has no curbside parking.
    // Its lane graph and signal positions are independent of this layer.
    std::vector<uint8_t> roads(128 * 128);
    roads[8] = 1;
    s.raster.assign(roads, 128);
    s.heights.resize(resolution * resolution);
    for (int z = 0; z < resolution; ++z)
        for (int x = 0; x < resolution; ++x)
            s.heights[z * resolution + x] =
                uint16_t(1350 + std::clamp(x - 2048, -256, 256) + 2 * std::clamp(z - 2048, -256, 256));
    s.terrain.bay = s.heights;
    s.aim({0, 0}, 124);
    s.life.prepare({}, s.streets, s.terrain);
    std::vector<Vehicle> last;
    bool red = false, green = false, amber = false;
    unsigned turning = 0, stopped = 0, moving = 0, passes = 0;
    for (int i = -120; i < 60 * 128; ++i) {
        s.sample(float(i) / 60);
        std::vector<Vehicle> now;
        for (const auto& v : s.cars) {
            auto k = kind(v);
            if (k >= Mast) {
                red |= k == Red;
                green |= k == Green;
                amber |= k == Amber;
                continue;
            }
            check(!(v.color & parkedCar), "unexpected synthetic parking");
            float x = std::sin(v.yaw), z = -std::cos(v.yaw);
            float up = (x + 2 * z) / 60.f, bank = (-z + 2 * x) / 60.f;
            check(std::abs(std::tan(v.pitch) - up) < .00004f, "front/rear tyre contact");
            check(std::abs(std::tan(v.roll) - bank * std::cos(v.pitch)) < .00004f, "right/left tyre contact");
            check(std::abs(v.y - .1 * elevation(s.heights, v.x, v.z, bayExtent)) < .0002, "wheel height");
            check(std::max(std::abs(v.x), std::abs(v.z)) < 62.f, "vehicle outside the block");
            check(v.x * z - v.z * x > 48.f, "one-way street direction");
            if (std::abs(x * z) > .18f)
                ++turning;
            if (!last.empty()) {
                auto previous = std::find_if(last.begin(), last.end(), [&](const Vehicle& q) {
                    return v.color == q.color && std::hypot(v.x - q.x, v.z - q.z) < .204f;
                });
                check(previous != last.end(), "vehicle discontinuity at a junction or clock boundary");
                float displacement = x * (v.x - previous->x) + z * (v.z - previous->z);
                check(displacement > -.001f, "motion reversed");
                stopped += displacement < .0001f;
                moving += displacement > .06f;
                passes += previous->x <= 0 && v.x > 0 && v.z < 0;
            }
            now.push_back(v);
        }
        check(!now.empty() && (last.empty() || last.size() == now.size()), "circuit population changed");
        last = std::move(now);
    }
    check(turning && moving && stopped && passes >= 3, "missing turn, motion, queue or seam traversal");
    check(red && green && amber, "missing signal phase");
    s.sample(-38.125f);
    auto previous = s.cars;
    s.sample(83193.375f);
    s.sample(-38.125f);
    check(identical(previous, s.cars), "scrubbing changed vehicle identities");
    s.frame.site.w = 4;
    s.sample(1);
    check(s.cars.empty() && s.people.empty(), "leaked poses outside the Bay");
    s.aim({0, 0}, 124);
    s.sample(std::numeric_limits<float>::quiet_NaN());
    check(s.cars.empty() && s.people.empty(), "nonfinite clock accepted");
    s.streets = network(true);
    s.life.prepare({}, s.streets, s.terrain);
    s.sample(2);
    check(s.cars.empty() && s.people.empty(), "private roads carried traffic");
    s.life.prepare({}, BayStreets{}, s.terrain);
    s.sample(4);
    check(s.cars.empty() && s.people.empty(), "stale map");
}

template <class T> std::vector<T> read(const fs::path& path, size_t count) {
    std::ifstream file(path, std::ios::binary);
    std::vector<T> data(count);
    check(bool(file.read(reinterpret_cast<char*>(data.data()), std::streamsize(count * sizeof(T)))),
          "truncated data");
    return data;
}
void mapped(const fs::path& root) {
    Scene s;
    s.streets.load(root / "bay.streets.bin");
    if (!s.streets.size() || !fs::exists(root / "bay.h16.bin") || !fs::exists(root / "bay.roads.bin"))
        return;
    s.heights = read<uint16_t>(root / "bay.h16.bin", resolution * resolution);
    s.terrain.bay = s.heights;
    s.raster.assign(read<uint8_t>(root / "bay.roads.bin", 8192 * 8192), 8192);
    s.life.prepare(loadDistrict(root, s.terrain, true), s.streets, s.terrain);
    const auto models = vehicles(), extra = streetModels();
    check(extra.size() == End - Taxi, "mesh table no longer matches road model ids");
    size_t moving = 0, parked = 0, signs = 0, people = 0, umbrellas = 0, lights = 0;
    for (Point p :
         std::array<Point, 5>{{{0, 1883}, {1027, 3826}, {1240, -600}, {-173, 3654}, {-3228, 1348}}}) {
        s.aim(p, 1.75f, 180., 0.);
        s.sample(2.625f);
        auto cars = s.cars;
        auto crowd = s.people;
        s.aim({-350, 180}, 25);
        s.sample(88);
        s.aim(p, 1.75f, 180., 0.);
        s.sample(2.625f);
        check(identical(cars, s.cars) && identical(crowd, s.people), "teleport changed street population");
        for (int i = 0; i < 18; ++i) {
            s.aim(p, i % 3 == 1 ? 48.f : 1.7f, 20 * i, i % 3 == 1 ? -35. : 2.);
            s.frame.stream.w = 1;
            s.frame.wind.z = float(i % 2);
            s.sample(i * 2.49f);
            size_t triangles = 0;
            Occupancy occupied;
            occupied.clear();
            for (auto& v : s.cars) {
                auto k = kind(v);
                auto& mesh = k < Taxi ? models.at(k) : extra.at(k - Taxi);
                triangles += mesh.indices.size() / 3;
                check(std::isfinite(v.x + v.y + v.z + v.pitch + v.yaw + v.roll), "nonfinite placement");
                if (k == Blade) {
                    ++signs;
                    check(v.color && !s.streets.name(v.color - 1).empty(), "unlinked name blade");
                }
                if (k >= Red)
                    ++lights;
                if (k >= Mast)
                    continue;
                Point q{v.x, v.z}, front{std::sin(v.yaw), -std::cos(v.yaw)};
                check(v.y > .25f, "vehicle in water");
                check(occupied.accept({q, front}, dimensions(k)), "overlapping cars");
                if (v.color & parkedCar) {
                    ++parked;
                    check(s.raster(q).curb < -.46f, "parked outside the kerb");
                    check(q.z < 1845 || q.z > 1892 || q.x < 0 || q.x > 12, "blocked a Steiner garage");
                } else
                    ++moving;
            }
            check(triangles <= triangleLimit, "triangle budget");
            people += s.people.size();
            for (auto& person : s.people) {
                auto q = person.root;
                check(std::abs(q.y - .1 * elevation(s.heights, q.x, q.z, bayExtent)) < .001,
                      "feet above grade");
                umbrellas += (person.fabric[0] >> 24) & 16u ? 1 : 0;
            }
        }
    }
    // Look straight down on the Ferry Building median. Generic poles
    // and bins used to sit inside the tram shelter and granite spheres.
    s.aim({3412.5f, -235.2f}, 145.f);
    s.sample(0.f);
    for (auto& v : s.cars) {
        auto k = kind(v);
        if (k != Mast && k != Lantern && k != Bin && k != Hydrant)
            continue;
        float x = v.x - 3461.7002f, z = v.z + 271.60473f;
        float u = .59130965f * x + .80644460f * z, inland = -.80644460f * x + .59130965f * z;
        bool median = std::abs(u) < 47.f && inland > 39.f && inland < 73.6f - .0016f * u * u;
        bool bikeLane = std::abs(u) < 46.f && inland > 23.f && inland < 29.f;
        bool ramp = u > 8.f && u < 20.f && inland > 84.5f && inland < 88.5f;
        check(!median && !bikeLane && !ramp, "generated fixture intersects Ferry Building plaza or bike lane");
    }
    check(people && umbrellas && parked && moving && lights, "missing street activity");
    std::cout << moving << " moving, " << parked << " parked, " << signs << " labels, " << people
              << " walkers, " << umbrellas << " umbrellas over 90 Bay views\n";
}
} // namespace
int main(int argc, char** argv) {
    try {
        synthetic();
        if (argc == 2)
            mapped(argv[1]);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
