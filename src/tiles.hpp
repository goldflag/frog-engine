#pragma once
#include "tile_io.hpp"
#include "world.hpp"

namespace frog {
constexpr int minZoom = 6, maxZoom = 15;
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
std::vector<TileKey> selectTiles(const Camera&, int width, int height, bool hasAlps = true,
                                 bool hasBay = false);
int pageIndex(TileKey k);

struct Page {
    uint32_t x{}, y{}, layer{}, edges{}; // layer packs slot + 1, fade and optional per-texel mask
    static constexpr uint32_t maskFlag = 1u << 16;
    static constexpr uint32_t depthFlag = 1u << 17;
    static constexpr uint32_t opticalFlag = 1u << 18;
};
using PageTable = std::array<Page, tableSize>;
void updatePageEdges(std::span<Page,64>, int zoom);
struct TileStatus {
    TileIoStats io{};
    int resident{}, wanted{}, matched{}, zoom{}, uploads{};
    uint64_t evictions{}, loaded{};
    bool online{}, coastalSurvey{}, opticalDepth{};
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
    uint64_t generation{};
    int find(TileKey key) const;
    void rebuild();
    void request();

  public:
    TileSet(std::filesystem::path cache, bool online, std::filesystem::path seed, uint64_t diskBudget);
    void tick(const Camera&, int width, int height, bool hasAlps, double dt, bool immediate = false,
              bool hasBay = false);
    void submitted() { pending = 0; }
    const PageTable& pages() const { return table; }
    std::span<const TileUpload> uploads() const { return {copies.data(), size_t(pending)}; }
    TileStatus stats() const { return status; }
    uint64_t revision() const override { return generation; }
    int zoomAt(Geo point) const override;
    std::optional<Pixel> waterSample(Geo) const override;
    double sample(Geo at, double distance, double base) const override;
};
double overviewAltitude(Geo at, bool hasAlps, const TileSet* tiles);
} // namespace frog
