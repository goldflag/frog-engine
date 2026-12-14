#pragma once
#include "pedestrians.hpp"
#include "street_life.hpp"

namespace frog {
class BayStreets;
struct District;
namespace bay {
class RoadMap;
}

// Local vehicles and pedestrians use the Bay chart. Their positions and
// phases depend on absolute world time, including after a jump or replay.
class BayMobility {
  public:
    BayMobility();
    ~BayMobility();
    void prepare(const District&, const BayStreets&, Terrain);
    // Append up to 1500 cars and props to the kinematic bridge fleet.
    void sample(const BayStreets&, const bay::RoadMap&, const Frame&, Terrain, uint32_t firstStreetModel,
                std::vector<Vehicle>& out);
    // Use the sidewalk routes selected in sample(). Replaces both outputs.
    void walkers(const Frame&, Terrain, std::vector<Pedestrian>& out, PedestrianCounts& counts);

  private:
    struct Cache;
    std::unique_ptr<Cache> cache;
};
} // namespace frog
