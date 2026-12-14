#include "tile_fixture.hpp"

namespace {
using namespace test_tiles;
constexpr TileKey alps{10, 534, 362};

void checkSpikes() {
    TilePixels page{{12, 3626, 1615}, {}, std::vector<uint16_t>(256 * 256, 834)};
    constexpr int spike = 94 * 256 + 212;
    page.heights[spike - 1] = 0;
    page.heights[spike] = 2176;
    page.heights[spike + 256] = 1417;
    page.heights[spike + 512 + 1] = 1671;
    page.heights[spike + 768 + 1] = 165;
    page.heights[spike - 3] = 887;
    page.heights[spike + 20] = 2200;
    for (int x = 0; x < 256; ++x)
        page.heights[256 * 140 + x] = 2990;
    auto original = page.heights;
    page.key.z = 10;
    page.repairElevationSpikes();
    require(page.heights == original, "retain coarse elevation changes");
    page.key.z = 12;
    page.repairElevationSpikes();
    for (int i : {spike - 1, spike, spike + 256, spike + 512 + 1, spike + 768 + 1})
        original[i] = 834;
    require(page.heights == original, "repair paired overshoot only, preserving ridge and isolated peak");
}

void checkSeed() {
    Scratch root;
    auto packaged = root.path / "starter";
    auto cache = root.path / "cache";
    auto file = path(packaged, alps);
    write(file, fixture(alps));
    auto stamp = fs::last_write_time(file);
    TileIO io(cache, false, 1, packaged);
    const TileKey keys[]{alps, alps, {0, 0, 0}, {9, -1, 0}, {13, 8192, 0}, {6, 0, 64}, {31, 0, 0}};
    io.request(keys);
    waitFor([&] { return io.stats().ready == 1; }, "read bundled tile");
    auto tile = io.pop();
    require(tile && tile->key == alps && tile->rgba.size() == 256 * 256 * 4 &&
                tile->heights.size() == 256 * 256,
            "tile shape");
    require(tile->rgba.front() == 128 && tile->rgba.back() == 255, "opaque JPEG");
    require(tile->heights.front() == 1235 && tile->heights.back() == 0, "Terrarium rounding and sea level");
    auto s = io.stats();
    require(s.hits == 1 && s.failures == 0 && !s.queued && !s.active && !s.bytes && !s.downloads,
            "deduplication and key range");
    require(!fs::exists(cache) && fs::last_write_time(file) == stamp, "read-only replay");
    const TileKey ocean[]{{10, 161, 397}};
    write(path(packaged, ocean[0]), fixture(ocean[0], true));
    io.request(ocean);
    waitFor([&] { return io.stats().ready == 1; }, "indexed photo over sea");
    auto sea = io.pop();
    require(sea && sea->rgba.front() == 132 && sea->rgba.back() == 255, "indexed photo expansion");
}

void checkInvalid() {
    Scratch cache;
    const TileKey keys[]{alps, {10, 535, 362}, {10, 536, 362}, {10, 537, 362}};
    auto damaged = fixture(alps);
    damaged.back() ^= 1;
    write(path(cache.path, keys[0]), damaged);
    write(path(cache.path, keys[1]), fixture(alps));
    write(path(cache.path, keys[2]), {1, 2, 3});
    TileIO io(cache.path, false);
    io.request(keys);
    waitFor(
        [&] {
            auto s = io.stats();
            return !s.queued && !s.active;
        },
        "offline validation");
    auto s = io.stats();
    require(!s.ready && s.failures == 3 && s.bytes == 0,
            "checksum, mismatched key, truncation, ordinary miss");
    io.request(keys);
    s = io.stats();
    require(!s.active && !s.queued && s.failures == 3, "bad entries back off");
}

void checkPriorities() {
    Scratch cache;
    std::vector<TileKey> keys;
    for (int i = 0; i < 44; ++i) {
        keys.push_back({10, 534, 362 + i});
        write(path(cache.path, keys.back()), fixture(keys.back()));
    }
    TileIO io(cache.path, false);
    io.request(keys);
    waitFor([&] { return io.stats().ready == 32; }, "ready queue reaches memory limit");
    auto s = io.stats();
    require(!s.active && s.queued == 12, "back pressure stops workers");
    auto selected = std::vector<TileKey>(keys.begin(), keys.begin() + 32);
    std::reverse(selected.begin(), selected.end());
    io.request(selected);
    auto first = io.pop();
    require(first && first->key == selected.front(), "decoded tiles follow changed camera priority");
    io.request(std::span(keys).last(1));
    waitFor([&] { return io.stats().ready == 1; }, "replacement priority");
    auto tile = io.pop();
    require(tile && tile->key == keys.back() && io.stats().hits == 33, "superseded ready tiles dropped");
    io.request(keys);
    io.request({});
    waitFor(
        [&] {
            auto current = io.stats();
            return !current.active && !current.queued && !current.ready;
        },
        "cancellation");

    // Interleave higher-priority misses with more than one ready queue of bundled hits.
    // No worker should reach the HTTP phase before exhausting the local work.
    TileIO seeded({}, true, 0, cache.path);
    keys.insert(keys.begin(), {{10, 10, 10}, {10, 10, 11}});
    seeded.request(keys);
    waitFor(
        [&] {
            seeded.request(keys);
            return seeded.stats().ready == 32;
        },
        "seed before network");
    auto stats = seeded.stats();
    require(stats.hits == 32 && stats.queued == 14 && stats.bytes == 0 && !stats.active && !stats.failures,
            "seeded tiles have priority over network misses");
    seeded.request({});
}

void checkBudget() {
    Scratch cache;
    auto file = path(cache.path, alps);
    auto second = path(cache.path, {10, 535, 362});
    auto size = fixture(alps).size();
    write(file, fixture(alps));
    write(second, fixture({10, 535, 362}));
    fs::last_write_time(file, fs::file_time_type::clock::now() - 2h);
    write(cache.path / "other.frog", Bytes(400, 42));
    // Only cache maintenance runs. Nothing is submitted for download.
    TileIO io(cache.path, true, size);
    waitFor([&] { return !fs::exists(file); }, "evict old cache entry");
    require(fs::exists(second) && fs::exists(cache.path / "other.frog"),
            "budget preserves recent and unowned files");
}

void checkLive() {
    Scratch cache;
    const TileKey keys[]{alps, alps};
    auto file = path(cache.path, alps);
    write(file, {0});
    std::optional<TilePixels> first;
    {
        TileIO io(cache.path, true);
        io.request(keys);
        waitFor(
            [&] {
                auto s = io.stats();
                return !s.active && !s.queued;
            },
            "real tile download", 20s);
        first = io.pop();
        auto s = io.stats();
        require(first && s.hits == 0 && s.downloads == 1 && s.bytes > 0, "real network pair");
        require(fs::file_size(file) == s.bytes + 28, "atomic replacement of bad cache file");
        auto [low, high] = std::minmax_element(first->heights.begin(), first->heights.end());
        std::cout << "Alps tile, " << s.bytes << " bytes, " << *low << " to " << *high << " m\n";
        require(*low < *high && *high > 3000 && *high < 5000, "Alpine elevation range");
    }
    TileIO replay(cache.path, false);
    replay.request(keys);
    waitFor([&] { return replay.stats().ready == 1; }, "offline replay");
    auto second = replay.pop();
    require(second && second->heights == first->heights && second->rgba == first->rgba,
            "bit-identical offline replay");
}
} // namespace

int main(int argc, char** argv) {
    try {
        checkSpikes();
        checkSeed();
        checkInvalid();
        checkPriorities();
        checkBudget();
        if (argc == 2 && std::string_view(argv[1]) == "--live")
            checkLive();
        std::cout << "Tile tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
