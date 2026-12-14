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
        exercise();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
