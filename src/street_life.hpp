#pragma once
#include "district.hpp"
#include "traffic.hpp"
#include <memory>

namespace frog {
class CityStream;
struct CityMap;

// Bits above the RGB payload of Vehicle::color on streamed road traffic.
// The light grid and coachwork shader share the parked state. Bits
// 24–27 select the registration and driver variation in coachwork.glsl.
inline constexpr uint32_t parkedCar = 0x80000000u, rightHandDrive = 0x40000000u,
                          yellowRearPlate = 0x20000000u, bluePlateEdge = 0x10000000u;

// Append this fleet to the shared vehicle buffer. The original vehicles()
// retain their existing zero-based model indices.
std::vector<Landmark> streetModels();
bool isStreetVehicle(uint32_t model, uint32_t firstStreetModel);

// Shared placement and mesh selection used on both road maps.
namespace street {
// The first eight entries are the Bay fleet in traffic.cpp. All the other
// indices are local to streetModels(), including the distance proxies.
enum Kind : uint32_t {
    Sedan,
    Compact,
    Crossover,
    Utility,
    Cargo,
    Pickup,
    Sport,
    Shuttle,
    Taxi,
    Hackney,
    Transit,
    Decker,
    SmallFar,
    TallFar,
    VanFar,
    BusFar,
    DeckerFar,
    NearSedan,
    NearCompact,
    NearCrossover,
    NearUtility,
    NearCargo,
    NearPickup,
    NearSport,
    TaxiVan,
    CityHire,
    LeftBus,
    BayBus,
    Mast,
    Lantern,
    Stop,
    Go,
    LeftStop,
    LeftGo,
    Posts,
    StopSign,
    Meter,
    Hydrant,
    Bin,
    Blade,
    Red,
    Amber,
    Green,
    // Keep the established fleet and Bay signal numbers stable.
    ManhattanHydrant,
    ManhattanBasket,
    PillarBox,
    WestminsterBin,
    ParisBasket,
    ParisPosts,
    TokyoGuard,
    End
};
struct Look {
    Kind kind;
    uint32_t rgb;
};

struct Pose {
    Point center;
    Point front;
};
constexpr size_t instanceLimit = 1500;
constexpr unsigned triangleLimit = 350000;
struct Dimensions {
    float length, width;
    unsigned triangles;
};
Look bayCar(uint32_t seed, bool parked);
Dimensions dimensions(Kind);
float axle(Kind fullDetailCar);
Kind distant(Kind);

// Fit a plane through four tyre patches. Pitch about local X then
// roll about the pitched Z axis. The right wheel rises by tan(roll)
// times its span, corrected for the tilt of the pitch axis.
struct Contact {
    float y, pitch, roll;
};
template <class Height> Contact contactPlane(Pose pose, float wheelbase, float track, Height height) {
    const auto [p, d] = pose;
    Point u{.5f * wheelbase * d.x, .5f * wheelbase * d.z};
    Point v{-.5f * track * d.z, .5f * track * d.x};
    float leftFront = height(Point{p.x + u.x - v.x, p.z + u.z - v.z});
    float rightFront = height(Point{p.x + u.x + v.x, p.z + u.z + v.z});
    float leftRear = height(Point{p.x - u.x - v.x, p.z - u.z - v.z});
    float rightRear = height(Point{p.x - u.x + v.x, p.z - u.z + v.z});
    float rise = (leftFront - leftRear + rightFront - rightRear) * .5f;
    float camber = (rightFront - leftFront + rightRear - leftRear) * .5f;
    float pitch = std::atan2(rise, wheelbase);
    return {.25f * (leftFront + rightFront + leftRear + rightRear), pitch,
            std::atan2(camber * std::cos(pitch), track)};
}

// Oriented rectangles only need testing in nine neighbouring cells. This
// catches overlapping carriageways, clipped tile aprons and side roads not
// covered by a signal, without comparing every pair in a dense terminal.
struct Occupancy {
    struct Body {
        Pose p;
        float half, side;
        uint16_t next;
        bool touches(const Body&) const;
    };
    std::array<uint16_t, 128 * 128> heads;
    std::array<Body, instanceLimit> bodies;
    uint16_t used;
    void clear() {
        heads.fill(0);
        used = 0;
    }
    bool accept(Pose, Dimensions);
};

} // namespace street

class StreetLife {
  public:
    StreetLife();
    ~StreetLife();
    // Output uses the active city chart, metres MSL and absolute simulation
    // seconds. Calls do not depend on the previous camera, timestep or clock.
    void sample(const CityStream&, const CityMap&, const Frame&, Terrain, uint32_t firstStreetModel,
                std::vector<Vehicle>& out);

  private:
    struct Cache;
    std::unique_ptr<Cache> cache;
};
} // namespace frog
