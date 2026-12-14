#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace frog {

// Web Mercator XYZ tiles, north to south, 256 x 256 pixels. Zoom levels 6 through 13.
struct TileKey {
    int z, x, y;
    bool operator==(const TileKey&) const = default;
};

struct TilePixels {
    TileKey key;
    std::vector<uint8_t> rgba;     // sRGB imagery, opaque
    std::vector<uint16_t> heights; // metres above sea level

    void repairElevationSpikes();
};

struct TileIoStats {
    int queued{}, active{}, ready{};
    uint64_t hits{}, downloads{}, failures{}, bytes{};
};

class TileIO {
  public:
    explicit TileIO(std::filesystem::path cache, bool online, uint64_t diskBudget = 1024ull << 20,
                    std::filesystem::path seed = {});
    ~TileIO();

    // Replace the working set, most urgent first. Pass an empty span to cancel remaining work.
    void request(std::span<const TileKey> missing);
    std::optional<TilePixels> pop();
    TileIoStats stats() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
} // namespace frog
