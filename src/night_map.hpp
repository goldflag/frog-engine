#pragma once

#include "airfields.hpp"
#include "tiles.hpp"
#include "vector_tile.hpp"

namespace frog {
// Long-range lighting uses the same vector source and upload queue as
// buildings. Each page carries two mipmapped channels and a bounded
// list of individual bright sources for the flight and reflection views.
inline constexpr int mainRoadZoom = 10, streetZoom = 12;
inline constexpr unsigned lightSlots = 64;
inline constexpr unsigned radianceSlots = 16, nightSlots = lightSlots+ radianceSlots;
// A local worker key outside the accepted tile pyramid. Radiance has a
// geographic grid of two-degree squares with a sixteen-sample apron.
inline constexpr int radianceKey = 1, radianceWidth = 180, radianceHeight = 90;
inline constexpr size_t lightBytes = vectorGroundSide * vectorGroundSide * 2;
inline constexpr size_t lightsPerTile = 4096, maxNightLights = lightSlots * lightsPerTile;
using LightTable = std::array<Page, 2 * 64 + radianceSlots>;
inline constexpr size_t pageUniformBytes = sizeof(PageTable) + sizeof(LightTable) + sizeof(RunwayTable);
static_assert(pageUniformBytes <= 16384);
inline bool lightLevel(int z) { return z == mainRoadZoom || z == streetZoom; }

inline bool nightLayer(int z) { return lightLevel(z) || z==radianceKey; }

std::vector<uint8_t> decodeNightMap(TileKey key, std::span<const uint8_t> pbf, LightSources* lights = nullptr);
LightSources resolveNightLights(TileKey key, std::span<const uint8_t> map);
std::vector<TileKey> selectNightTiles(const Camera&, bool radiance=false);

class NightMap {
    struct Entry {
        TileKey key{};
        uint64_t touched{};
        float alpha{};
        bool ready{};
        LightSources lights{};
    };
    std::array<Entry, nightSlots> slots{};
    int find(TileKey key) const;

  public:
    std::vector<TileKey> wanted;
    void request(uint64_t frame, std::vector<TileKey>& missing);
    int receive(TileKey key, LightSources lights = {});
    uint32_t gather(const Frame&, const LightTable&, std::span<Float4> vertices) const;
    void advance(double seconds, bool instant);
    LightTable table() const;
    unsigned matched(bool radiance=false) const;
};
} // namespace frog
