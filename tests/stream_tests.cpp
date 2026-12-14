#include "tile_fixture.hpp"
#include "tiles.hpp"

namespace {
using namespace test_tiles;

// Mirror the array-layer uploads a Vulkan submission would see. A table entry
// may fall back to a coarser level but must never point at someone else's map.
struct Mirror {
    std::array<std::optional<TileKey>, capacity> keys{};
    void submit(TileSet& tiles) {
        require(tiles.uploads().size() <= uploadLimit, "frame upload budget");
        for (auto upload : tiles.uploads()) {
            require(upload.index >= 0 && upload.index < capacity, "array layer");
            keys[upload.index] = upload.pixels->key;
        }
        tiles.submitted();
        int visible = 0;
        for (int j = 0; j < tableSize; ++j) {
            auto page = tiles.pages()[j];
            if (!page.layer)
                continue;
            ++visible;
            TileKey key{minZoom + j / 64, int(page.x), int(page.y)};
            int layer = int(page.layer & 255) - 1;
            require(layer >= 0 && layer < capacity && keys[layer] == key, "stale image after eviction");
            require(pageIndex(key) == j, "wrong page address");
            require(page.layer >> 8 <= 255, "opacity byte");
        }
        auto stats = tiles.stats();
        require(visible <= stats.resident && stats.resident <= capacity, "resident budget");
        require(stats.loaded == stats.evictions + stats.resident, "eviction accounting");
        require(stats.io.ready + stats.io.active <= 32, "decoder budget");
    }
};
void checkDetailFallback() {
    Scratch seed;
    // Near the antimeridian, away from all edge fades at both zooms.
    constexpr double side = 1 << 15;
    Geo eye{std::atan(std::sinh(360. * rad * 1.5 / side)) / rad, 180. - 360. * 2.5 / side, 250.};
    Camera cam{position(eye.lat, eye.lon, eye.alt), 90 * rad, -18 * rad};
    for (int z : {13, 15}) {
        TileKey key{z, ((1 << 15) - 3) >> (15 - z), ((1 << 14) - 2) >> (15 - z)};
        write(path(seed.path, key), fixture(key));
        TileSet tiles({}, false, seed.path, 0);
        Mirror gpu;
        waitFor(
            [&] {
                tiles.tick(cam, 1440, 900, false, 0., true);
                gpu.submit(tiles);
                return tiles.zoomAt(eye) == z && tiles.stats().loaded == (z == 13 ? 1u : 2u);
            },
            "missing offline detail at the date line");
        // The west half of the fixture is 1234.5 m and the east half is
        // sea level. At z15 the eye bisects those samples. At z13 both
        // taps stay on the plateau, including when z14 is absent.
        const double height = tiles.sample(eye, 0., -500.);
        require(std::abs(height - (z == 13 ? 1234.5 : 617.25)) < .001, "fractional detail at the date line");
        require(std::abs(tiles.sample(eye, 20000., -500.) - 1234.5) < .001,
                "distant parent across missing z14");
        Geo east = eye;
        east.lon += 360. * .25 / side;
        require(tiles.sample(east, 0., -500.) == (z == 13 ? 1234.5 : .0), "sample uses sharpest terrain");
        require(!tiles.stats().io.downloads && !tiles.stats().io.failures, "offline high zoom is optional");
    }
}
void exercise() {
    Scratch seed;
    // 45 degrees of longitude moves every level by a multiple of eight,
    // forcing collisions in the page table even before layers are evicted.
    auto at = [](double lon) { return Camera{position(11, lon, 3000), 0., -90 * rad}; };
    auto visible = [](Camera c) { return selectTiles(c, 1440, 900, false); };
    constexpr double stops[]{0., 45., 90., 135., 180., -135., -90., -45., 0.};
    for (double lon : stops) {
        for (auto key : visible(at(lon)))
            write(path(seed.path, key), fixture(key));
    }
    TileSet tiles({}, false, seed.path, 0);
    Mirror gpu;
    bool retried = false;
    for (double lon : stops) {
        auto camera = at(lon);
        auto expected = visible(camera);
        auto before = tiles.stats().loaded;
        tiles.tick(camera, 1440, 900, false, .11);
        waitFor(
            [&] {
                tiles.tick(camera, 1440, 900, false, 1. / 60.);
                if (!retried && !tiles.uploads().empty()) {
                    // Simulate an out-of-date swapchain. Unsubmitted image copies
                    // must be kept until the next successful draw.
                    auto first = tiles.uploads().front();
                    tiles.tick(camera, 1440, 900, false, 1. / 60.);
                    require(!tiles.uploads().empty() && tiles.uploads().front().index == first.index &&
                                tiles.uploads().front().pixels == first.pixels,
                            "missing upload retry");
                    retried = true;
                }
                gpu.submit(tiles);
                auto stats = tiles.stats();
                return stats.matched == int(expected.size()) && !stats.io.active && !stats.io.ready &&
                       !stats.io.queued && !stats.uploads;
            },
            "streaming failed to converge");
        tiles.tick(camera, 1440, 900, false, .50);
        gpu.submit(tiles);
        require(tiles.stats().loaded == before + expected.size(), "entire window reloaded");
        for (auto key : expected) {
            auto p = tiles.pages()[pageIndex(key)];
            require(p.x == unsigned(key.x) && p.y == unsigned(key.y) && (p.layer >> 8) == 255,
                    "current view loses to stale collision");
        }
        auto h = tiles.sample(geographic(camera.eye), 10., -1.);
        require(tiles.zoomAt(geographic(camera.eye)) == maxZoom, "sharpest centre tile");
        require(overviewAltitude({11, lon, 24000}, false, &tiles) == 24000, "cached place stays close");
        require(h >= 0 && h <= 1235., "fallthrough despite full coverage");
        require(tiles.sample({90, 0, 0}, 10., 42.) == 42., "pole retains base");
    }
    auto stats = tiles.stats();
    require(retried && stats.evictions > 0 && stats.io.failures == 0, "insufficient cache pressure");
    std::cout << stats.loaded << " uploads, " << stats.evictions << " evictions, no stale pages\n";
}
} // namespace
int main() {
    try {
        checkDetailFallback();
        exercise();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
