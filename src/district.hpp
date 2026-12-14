#pragma once
#include "world.hpp"
#include <filesystem>

namespace frog {
// These plain records are also std430 storage buffer elements. Metres remain
// local to one small chart until the vertex stage maps them onto the sphere.
struct Point {
    float x, z;
};
// Entry zero draws a simplified box. Indices 1 through 11 are the shared
// indirect batches for the baked district and streamed footprints.
inline constexpr uint32_t shapes[] = {0, 4, 6, 8, 12, 16, 24, 32, 64, 128, 256, 1024};
Float4 equipment(const Point* loop, const uint32_t* indices, uint32_t n, Point p);
struct Building {
    Float4 center; // horizontal centre, absolute eaves, bounding sphere radius
    Float4 axes;   // direction of longest edge, half lengths along it and across
    uint32_t first, count, roof, bin;
    uint32_t seed, paint;
    float base, floor; // base of mesh, local datum for window floors
    // Centre and inscribed clearance for rooftop equipment. Negative
    // clearance reuses xy for the shared ground sample of a stepped lot.
    // In that case a magnitude > 1.7 m certifies clearance at center.xz.
    Float4 equipment;
};
struct Crown {
    uint32_t position, traits;
};
struct Group {
    Float4 sphere;
    uint32_t first, count, trees, reserved;
};
struct Batch {
    // VkDrawIndirectCommand followed by the portion of the instance list
    // this draw owns. The scan reports overflow via the high bit of words.
    uint32_t vertices, instances, firstVertex, firstInstance, start, capacity;
    uint32_t mask, words; // visibility bitset for this draw
};
static_assert(sizeof(Building) == 80 && sizeof(Group) == 32 && sizeof(Batch) == 32);
inline constexpr uint32_t passBatches = 16;
inline constexpr uint32_t farTree = 12;
inline constexpr uint32_t shadowSize = 3072;
// The two viewports share the original projection, image and caster lists.
// light.glsl maps the same snapped neighbourhood into the upper right tile.
namespace shadowAtlas {
inline constexpr uint32_t farSide = 2048, nearSide = shadowSize - farSide;
inline constexpr float view = 16384.f, travel = view * .25f, center = nearSide * .5f;
inline constexpr float lower = center - travel - view * .5f;
inline constexpr float upper = farSide + center + travel + view * .5f;
constexpr bool supported(uint32_t width, uint32_t height, float low, float high) {
    return width >= view && height >= view && low <= lower && high >= upper;
}
} // namespace shadowAtlas
struct GroupRange {
    uint32_t first{}, buildings{}, trees{}, firstTree{}, crowns{};
};
struct DrawTable {
    std::array<Batch, passBatches * 2> draws{};
    uint32_t capacity{}, maskWords{}, maxTrees{};
    uint32_t firstStreetTree{}, streetTreeCount{};
    std::array<GroupRange, 5> region{};
};
struct District {
    std::vector<Building> buildings;
    std::vector<uint64_t> identities;
    std::vector<Point> points;
    std::vector<uint32_t> triangles;
    std::vector<Crown> trees;
    std::vector<Group> groups;
    DrawTable table;
};
uint32_t recipe(uint64_t identity);
District loadDistrict(const std::filesystem::path&, Terrain, bool forests = true);
void frameShadow(Frame&, bool available, float datum = 0, bool closeMap = false);
} // namespace frog
