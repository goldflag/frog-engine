#pragma once
#include "street_life.hpp"
#include "tile_io.hpp"

namespace frog::shibuya {
// Metres east and south of the surveyed scramble. The current z14 street
// tile contains all five crossings and the whole plaza on its south side.
inline constexpr TileKey key{14, 14549, 6452};
inline constexpr Geo junction{35.659533, 139.700521};
inline constexpr double cycle = 140.;
Point origin(Geo tileCenter);

enum class Arm : uint8_t { none, west, east, north, south };
struct Signal {
    Arm from;
    Point position, facing;
};
inline constexpr Signal heads[]{
    {Arm::west, {-33., -10.33f}, {.992f, .125f}},
    {Arm::east, {27.4f, 17.2f}, {-.992f, -.125f}},
    {Arm::north, {22.3f, -22.8f}, {-.256f, .967f}},
    {Arm::south, {-20.3f, 25.3f}, {.507f, -.862f}},
};
bool green(Arm, double seconds);
Arm approach(Point fromPivot, Point tangent);
// All through streets are one-way directed lanes in the source. The
// pivot is measured along each lane so we can preserve its car IDs and
// absolute distances at every spatial culling boundary.
struct Passage {
    float distance;
    uint32_t sequence;
    bool bus;
};
inline constexpr unsigned fleet = 8;
using Traffic = std::array<Passage, 3 * fleet>;
Traffic cars(Arm, double seconds);
street::Pose align(Arm, float distance, street::Pose relative);

struct Person {
    Point position, heading;
    float travelled, moving;
    uint32_t id;
};
struct Crowd {
    std::array<Person, 160> people;
    size_t count;
};
Crowd crossing(double seconds);
} // namespace frog::shibuya
