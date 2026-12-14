#pragma once
#include "tile_io.hpp"

namespace frog {
struct Sight;
struct VectorTile;
// FMS2 holds zoom-14 rings and zoom-13 oriented volumes. The two vector
// workers share the encoded bytes, never a city-wide decoded mesh.
class ManhattanSurvey {
    struct Page {
        TileKey key;
        uint32_t offset, bytes;
    };
    std::vector<Page> index;
    std::vector<uint8_t> body;

  public:
    static bool landmark(const Sight&);
    static void skyline(VectorTile&, std::span<const uint8_t>);
    bool load(const std::filesystem::path&);
    std::span<const uint8_t> page(TileKey) const;
};
} // namespace frog
