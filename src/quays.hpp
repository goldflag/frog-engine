#pragma once
#include "world.hpp"
#include <memory>

namespace frog {
struct CityEntry;
struct CityMap;

inline constexpr uint32_t maxQuays = 16384, quayVertices = 36;
inline constexpr uint32_t maxQuayLights = 1536;

// A swept, mitred block in the active city chart. Both edges run in the
// same direction. The first faces the river. Heights use the river datum.
struct Quay {
    Float4 ends, back;
    Float4 grade; // bottom, top, station (metres along the bank), material and city
};
static_assert(sizeof(Quay) == 48 && alignof(Quay) == 16);

// One glow at the centre of each glass housing. Positions use the
// current city chart, including the tide level. See fixture.vert.
uint32_t quayLights(std::span<const Quay>, float datum, std::span<Float4> emitters);

class Quays {
  public:
    Quays();
    ~Quays();
    double floor(std::span<const CityEntry>, Geo at, Float4 water, double terrain);
    uint32_t sample(std::span<const CityEntry>, const CityMap&, const Frame&, std::span<Quay> out);

  private:
    struct Cache;
    std::unique_ptr<Cache> cache;
};
} // namespace frog
