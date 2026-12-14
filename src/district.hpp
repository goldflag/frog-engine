#pragma once
#include "world.hpp"
#include <filesystem>

namespace frog {
// These plain records are also std430 storage buffer elements. Metres remain
// local to one small chart until the vertex stage maps them onto the sphere.
struct Point {
    float x, z;
};
struct Building {
    Float4 center; // horizontal centre, absolute eaves, bounding sphere radius
    Float4 axes;   // direction of longest edge, half lengths along it and across
    uint32_t first, count, roof, bin;
    uint32_t seed, paint;
    float base, floor; // base of mesh, local datum for window floors
    Float4 equipment;  // centre and inscribed clearance for rooftop equipment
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
struct GroupRange {
    uint32_t first{}, buildings{}, trees{}, firstTree{}, crowns{};
};
struct DrawTable {
    std::array<Batch, passBatches * 2> draws{};
    uint32_t capacity{}, maskWords{}, maxTrees{};
    std::array<GroupRange, 4> region{};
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
void frameShadow(Frame&, bool available, float datum = 0);
} // namespace frog
