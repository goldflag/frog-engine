#include "district.hpp"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace frog;
void check(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
int main(int argc, char** argv) {
    check(argc == 2, "expected the data directory");
    const std::filesystem::path data = argv[1];
    for (auto g : {Geo{bayLat, bayLon, 0}, Geo{37.831, -122.47, 75}, Geo{37.732, -122.339, 590}}) {
        auto p = fromBayChart(bayChart(g));
        check(std::abs(g.lat - p.lat) + std::abs(g.lon - p.lon) < 1e-10 && g.alt == p.alt, "bay roundtrip");
    }
    std::vector<uint16_t> dem(resolution * resolution, 185);
    Terrain t{};
    t.bay = dem;
    check(std::abs(t.surface({bayLat, bayLon, 0}) - 18.5) < 1e-5, "decimetre surface");
    check(t.surface(fromBayChart({12288, 0, 0})) == 0, "coarse fallback");
    check(recipe(50) != recipe(51) && recipe(50) != recipe(1ull << 32 | 50), "64-bit identity mix");
    auto frame = frameOf({position(bayLat, bayLon, 350)}, 1280, 720, 0, 1.5, 1, 0);
    frame.shadow.w = 1;
    frameShadow(frame, true);
    check(frame.shadow.w == 1 && frame.site.w == 1 && std::abs(frame.bay.x) < .01, "near shadow");
    frame.sun.y = -1;
    frameShadow(frame, true);
    check(frame.shadow.w == 0, "night skip");
    if (!std::filesystem::exists(data / "bay.buildings.bin"))
        return 0;
    if (std::ifstream h(data / "bay.h16.bin", std::ios::binary); h) {
        h.read(reinterpret_cast<char*>(dem.data()), dem.size() * sizeof(uint16_t));
        check(bool(h), "bay grid size");
        check(t.surface({37.752, -122.447, 0}) > 250 && t.surface({37.82, -122.495, 0}) < 1,
              "georegistration");
    }
    auto scene = loadDistrict(data, t);
    check(scene.buildings.size() > 160000 && scene.buildings.size() < 250000, "city coverage");
    check(scene.buildings.size() == scene.identities.size(), "stable footprint keys");
    uint32_t total = 0, words = 0;
    size_t tall = 0;
    for (auto& b : scene.buildings) {
        check(recipe(scene.identities[size_t(&b - scene.buildings.data())]) == b.seed,
              "footprint identity after reordering");
        check(b.center.y > b.base && b.center.w > 0 && b.axes.z > .1 && b.axes.w > .1 && b.bin < farTree,
              "valid shape");
        check(b.count >= 3 && b.count * 9 - 6 <= scene.table.draws[b.bin].vertices, "geometry bin");
        check(b.first + b.count <= scene.points.size() &&
                  b.roof + (b.count - 2) * 3 <= scene.triangles.size(),
              "bounded mesh");
        tall += b.center.y - b.base > 100;
    }
    check(tall > 90, "downtown skyline");
    auto& table = scene.table;
    for (uint32_t i = 0; i < table.draws.size(); i++) {
        auto d = table.draws[i];
        check(d.firstVertex == i << 14 && d.start == total && d.instances == 0 && d.vertices < 16384,
              "indirect layout");
        total += d.capacity;
        check(d.mask == words && (!d.capacity || d.words * 32 >= d.capacity), "disjoint visibility masks");
        words += d.words;
    }
    check(total == table.capacity && words == table.maskWords && table.region[1].buildings > 0,
          "batch ownership");
    std::cout << scene.buildings.size() << " buildings, " << tall << " tall, " << scene.trees.size()
              << " trees, " << scene.groups.size() << " groups\n";
}
