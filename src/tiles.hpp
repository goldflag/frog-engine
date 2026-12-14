#pragma once
#include "tile_io.hpp"
#include "world.hpp"

namespace frog {
constexpr int minZoom = 6, maxZoom = 13;
constexpr int tileWidth = 256, tilePixels = tileWidth * tileWidth;
constexpr int capacity = 160;
constexpr int tableSize = 64 * (maxZoom - minZoom + 1);
constexpr int uploadLimit = 3;
constexpr int requestLimit = 112;
constexpr size_t tileBytes = tilePixels * 6;
struct TileCoord {
    double x, y;
};
TileCoord mercator(Geo at, int z);
std::vector<TileKey> selectTiles(const Camera&, int width, int height, bool local = true);
int pageIndex(TileKey k);

struct Page {
    uint32_t x{}, y{}, layer{}, edges{}; // slot + 1 and fade in layer, four neighbour weights in edges
};
using PageTable = std::array<Page, tableSize>;
struct TileStatus {
    TileIoStats io{};
    int resident{}, wanted{}, matched{}, zoom{}, uploads{};
    uint64_t evictions{}, loaded{};
    bool online{};
};
struct TileUpload {
    int index;
    const TilePixels* pixels;
};

// A fixed-size, shared CPU and GPU page cache. The GPU reads a frame-local table
// only after that frame's pending image copies. Failed presentation retries them.
class TileSet final : public HeightLayer {
    struct Entry {
        std::optional<TilePixels> data;
        uint64_t touched{};
        double alpha{};
    };
    std::array<Entry, capacity> entries{};
    PageTable table{};
    std::array<TileUpload, uploadLimit> copies{};
    int pending{};
    std::vector<TileKey> wanted, missing;
    TileStatus status{};
    std::unique_ptr<TileIO> io;
    uint64_t frame{};
    double rescan{};
    bool dirty{};
    int find(TileKey key) const;
    void rebuild();
    void request();

  public:
    TileSet(std::filesystem::path cache, bool online, std::filesystem::path seed, uint64_t diskBudget);
    void tick(const Camera&, int width, int height, bool hasAlps, double dt, bool immediate = false);
    void submitted() { pending = 0; }
    const PageTable& pages() const { return table; }
    std::span<const TileUpload> uploads() const { return {copies.data(), size_t(pending)}; }
    TileStatus stats() const { return status; }
    int zoomAt(Geo point) const;
    double sample(Geo at, double distance, double base) const override;
};
double overviewAltitude(Geo at, bool hasAlps, const TileSet* tiles);
} // namespace frog
