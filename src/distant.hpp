#pragma once
#include "tile_io.hpp"
#include "world.hpp"

namespace frog {
inline constexpr uint32_t distantLimit = 2048;
struct SkylineBlock {
    Float4 shape; // Local centre east and south in metres, cosine and sine of the footprint angle
    Float4 size;  // Half-width, half-depth, height above ground in metres, 0xRRGGBB as a numeric float
};
static_assert(sizeof(SkylineBlock) == 32);

struct DistantPage {
    TileKey key{};
    Geo origin{};
    double span{}; // Width in metres at the tile centre
    std::vector<SkylineBlock> blocks;
};

// Uncompressed zoom 13 OpenMapTiles bytes. Invalid tiles throw std::runtime_error.
DistantPage decodeDistant(TileKey key, std::span<const uint8_t> uncompressedPbf);
} // namespace frog
