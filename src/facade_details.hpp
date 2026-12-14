#pragma once
#include "world.hpp"
#include <memory>

namespace frog {
class CityStream;
struct CityEntry;
struct CityMap;
struct District;
namespace bay {
class RoadMap;
}

inline constexpr uint32_t maxFacadeDetails = 16384;

// An instanced box in the parent footprint's local chart. Depth points
// outwards along (t.z, -t.x). Bay centres are absolute chart coordinates.
struct FacadePart {
    Float4 center;                 // x, height (page-relative or MSL), z, half height
    Float4 axes;                   // unit tangent x and z, half width, half depth
    uint32_t rgb;                  // 24-bit paint, with an optional sign in the high byte on glass
    uint32_t seed, kind, building; // page-relative index or absolute Bay building ID
};
static_assert(sizeof(FacadePart) == 48 && alignof(FacadePart) == 16);

class FacadeDetails {
  public:
    FacadeDetails();
    ~FacadeDetails();
    // Keep only geometry needed for frontage selection. The renderer can
    // release its uploads and move the district into the picking layer.
    void setBay(const District&);
    void setBayRoads(std::span<const uint8_t> bc5, uint32_t side = 8192);
    // Valid throughout the lifetime of FacadeDetails. The empty map
    // reports 12.8 m outside the road and a half-width of zero.
    const bay::RoadMap& bayRoads() const;
    void sampleBay(const Frame&, Terrain, std::vector<FacadePart>& out);

    // Replaces out, preserving its storage. Only close, visible z14 walls
    // are included. There is no retained reference to the streamed pages.
    void sample(const CityStream&, const CityMap&, const Frame&, Terrain, std::vector<FacadePart>& out);
    void sample(std::span<const CityEntry>, const CityMap&, const Frame&, Terrain,
                std::vector<FacadePart>& out);

  private:
    struct Cache;
    std::unique_ptr<Cache> cache;
};
} // namespace frog
