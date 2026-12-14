#pragma once

#include "mesh_builder.hpp"

namespace frog::architecture {
// mark.vert passes the tag to the night lighting code. Glazing and signs
// keep their own materials and UVs.
inline constexpr uint32_t palaceLight = 0x504d0000u, countyLight = 0x43480000u;
inline constexpr uint32_t towerBridgeLight = 0x54420000u;
inline void floodlitStone(Builder& b, uint32_t tag) {
    for (auto& v : b.meshes.back().vertices)
        if (v.material == ashlar)
            v.material |= tag;
}

// The builder is already aligned with the long axis of each mapped footprint.
void palaceOfWestminster(Builder&);
void countyHall(Builder&);
} // namespace frog::architecture
