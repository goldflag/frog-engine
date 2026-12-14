#pragma once
#include "city_stream.hpp"

namespace frog {
inline constexpr unsigned maxBankClusters=4096,bankVertices=192;
struct BankCluster {
    Float4 anchor; // x, lake level, z, seed as a unit float
    Float4 span;   // along-shore direction xz, width, height
    Float4 style;  // stone, rush or shrub, maturity, pigment, vigour
};
void prepareLakeBanks(VectorTile&);
uint32_t sampleLakeBanks(std::span<const CityEntry>,const CityMap&,const Frame&,bool vegetation,
                         std::span<BankCluster> output);
} // namespace frog
