#pragma once

#include <cstdint>

namespace frog::architecture {
struct Builder;
}

namespace frog::alamo {
void paintedLadies(architecture::Builder&);
void parkHouse(architecture::Builder&);
bool replaces(float east, float south, float height);
uint32_t streetTree(uint32_t position, uint32_t traits);
} // namespace frog::alamo
