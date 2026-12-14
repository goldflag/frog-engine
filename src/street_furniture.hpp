#pragma once
#include "street_life.hpp"

namespace frog {
struct VectorTile;
}
namespace frog::architecture {
struct Builder;
}
namespace frog::street {
struct Prop {
    Pose pose;
    Look look;
    bool east{};
};
void installFurniture(std::vector<Prop>&, std::span<const Prop> proposals, const VectorTile&);
void appendFurniture(architecture::Builder&);
Dimensions furnitureSize(Kind);
} // namespace frog::street
