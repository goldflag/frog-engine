#pragma once
#include "district.hpp"
#include "landmarks.hpp"
#include <memory>

namespace frog {
class CityStream;
struct CityMap;
struct CityEntry;

inline constexpr uint32_t maxPedestrians = 224, pedestrianModelCount = 24;
using PedestrianCounts = std::array<uint32_t, pedestrianModelCount>;

// One Vulkan instance. Bind nine float4s then two uint4s, in this order.
// Joint pairs are (cos,sin), measured from the vertical in the sagittal plane.
struct Pedestrian {
    Float4 root;                            // feet in active chart (MSL), stature scale
    Float4 body;                            // cos heading, sin heading, width and depth scale
    Float4 trunk;                           // hip height, lateral shift, shoulder twist, head turn
    Float4 leftLeg, rightLeg, feet;         // thigh & shin per leg, left & right shoe
    Float4 leftArm, rightArm;               // upper arm & forearm
    Float4 motion;                          // head inclination, lean, cloth motion, visibility
    std::array<uint32_t, 4> fabric, detail; // sRGB plus variation in high bytes
};
static_assert(sizeof(Pedestrian) == 176 && offsetof(Pedestrian, fabric) == 144);

// Indexed, shared bind poses. Each outfit has three consecutive levels of
// detail, most detailed first. The second half have open umbrellas.
std::vector<Landmark> pedestrianModels();

// Clear part of a sidewalk in the source chart. Waiting packs a
// two-bit count of people by each end (start first). Two-way paths
// reserve a passing lane on either side of the axis.
struct WalkRoute {
    Point start, axis;
    float length, speed;
    uint32_t seed;
    unsigned walkers, waiting;
    bool wide, social;
    // A nonzero period schedules one traverse of a crosswalk on green,
    // followed by a wait on the far curb until the next release.
    uint8_t release{}, period{};
};

class Pedestrians {
  public:
    Pedestrians();
    ~Pedestrians();
    // Replace both outputs. Instances are contiguous in pedestrianModels order.
    void sample(const CityStream&, const CityMap&, const Frame&, Terrain, std::vector<Pedestrian>& out,
                PedestrianCounts& counts);

    void sample(std::span<const CityEntry>, const CityMap&, const Frame&, Terrain,
                std::vector<Pedestrian>& out, PedestrianCounts& counts);

    void sampleBay(std::span<const WalkRoute>, const Frame&, Terrain, std::vector<Pedestrian>& out,
                   PedestrianCounts& counts);

  private:
    struct Cache;
    std::unique_ptr<Cache> cache;
};
} // namespace frog
