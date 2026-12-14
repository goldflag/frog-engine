#pragma once
#include "district.hpp"
#include "tile_io.hpp"

namespace frog {
inline constexpr uint32_t maxVectorBuildings = 16384, maxVectorPoints = 98304, maxVectorIndices = 245760,
                          maxVectorTrees = 32768, vectorGroundSide = 512, maxBridgeSpans = 2048;
// Road endpoints use 1/64 of a map pixel and a 128 pixel apron, keeping
// centimetre detail independent of the ECEF and chart origins. The packed
// line is shared with the fragment shader, which resolves precise kerbs.
inline constexpr uint32_t maxStreetLines = 32768;
// With zero basin ID, one denotes unlabelled water during decode and
// two denotes a narrow stream, which always follows the terrain.
inline constexpr uint8_t streamBed = 2;
struct StreetLine {
    uint32_t a, b;
    uint32_t traits; // width in cm (low 12), flags, distance along path in 1/64 m
    uint32_t seed;
    // Bit 12 encodes a one-way road. On a path it means that the
    // footway does not follow the terrain (stairs, bridge or viaduct).
    bool groundWalk() const {
        auto width = traits & 4095u;
        return !(traits & 0xf000u) && (width == 210 || width == 260);
    }
    bool operator==(const StreetLine&) const = default;
};
static_assert(sizeof(StreetLine)==16);
// Probes chosen on the tile worker, preferably away from shore. The
// height tiles may only become available after this vector page arrives.
struct Lake {
    std::array<Geo, 11> probes{};
    uint32_t area{}, count{};
};
inline constexpr uint32_t lakeSlots=32; // 5-bit index, zero is dry land
using LakeLevels = std::array<float, lakeSlots>;
struct LakeEdge {
    Point a,b; // water lies to the right of the segment in map space
    uint32_t seed;
    uint8_t id,cover;
};
struct VectorTree {
    Point center;
    uint32_t traits; // quarter-metre height, conifer, curbside census flag, variation
    // Bit 9 is variation outside this envelope. Keep it unchanged there.
    static constexpr uint32_t curbside = 1u << 9;
    static constexpr bool censusPage(TileKey key) {
        return key.z == 14 && key.x >= 4822 && key.x <= 4830 && key.y >= 6149 && key.y <= 6162;
    }
};
struct BridgeSpan {
    Point begin, end;
    float width, clearance; // Full deck width and estimated height above water, in metres
    int32_t layer;
    uint32_t flags; // bit 0 rail, bit 1 motorway, bit 2 foot/cycle path, bits 3/4 begin/end on dry land
};

// Positions use a local equirectangular chart centred on this Web Mercator tile.
// X and Z are metres east and south. Elevations are relative to a foundation at zero.
// One range per 4x4 subdivision of a long-range lighting page.
// Only the night decoder populates these, in row-major block order.
struct LightSources {
    std::array<uint16_t, 17> offsets{};
    std::vector<Float4> points;
};
struct VectorTile {
    TileKey key{};
    Geo origin{};
    double span{}; // width in metres at origin.lat
    std::vector<Building> buildings;
    std::vector<uint64_t> identities;
    std::vector<Point> points;
    std::vector<uint32_t> triangles; // zero-based within each footprint
    std::vector<VectorTree> trees;
    std::vector<BridgeSpan> bridges;
    LightSources lightSources;
    // North-up 512² RGBA. Asphalt, water, vegetation and contact shade / street lamps.
    std::vector<uint8_t> ground;
    // Coverage of channels that use the regional river datum. Inland
    // ponds and reservoirs remain visible in ground but never cut a terrace.
    std::vector<uint8_t> channels;
    // Optional, one-based basin index in the high five bits. The low
    // three bits blend the bank into the original elevation, or flag a stream.
    std::vector<uint8_t> basins;
    std::vector<Lake> lakes;
    std::vector<LakeEdge> lakeEdges;
    // Per pixel, a one-based nearest street index (low 16 bits) and
    // a local skyline (11 bits at half-metre precision plus 5 paint bits).
    // When height is zero, the 5 paint bits can instead hold 2 bits of
    // pedestrian plaza coverage and a 3-bit regional paving index.
    std::vector<uint32_t> surface;
    std::vector<StreetLine> streets;
    // GPU copy of the centre lines and their crossing approaches. Traffic
    // and pedestrian generation still use the complete original seeds.
    std::vector<uint32_t> streetPaint;
    bool ocean{}; // At least one explicit open-sea polygon, excluded from lake fitting.
    bool surveyedSkyline{}; // Parent tile has the Manhattan tower and landmark exclusions.
};

// An empty surveyed page is an observed absence of crowns. A missing
// one preserves the inference from the ordinary land cover polygons.
struct CanopyPage {
    static constexpr uint32_t width = vectorGroundSide / 2;
    static constexpr uint32_t maskBytes = width * width / 8;
    std::span<const uint8_t> woodland;
    std::span<const uint32_t> crowns;
    explicit operator bool() const { return woodland.size() == maskBytes; }
};

// Expects uncompressed OpenMapTiles vector bytes at zoom 14. Invalid input
// and excessive geometry throw std::runtime_error on the calling worker.
VectorTile decodeVectorTile(TileKey key, std::span<const uint8_t> pbf,
                            std::span<const uint8_t> survey = {}, CanopyPage canopy = {});
} // namespace frog
