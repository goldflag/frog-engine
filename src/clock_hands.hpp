#pragma once
#include "mesh_builder.hpp"

namespace frog::architecture {
// Build the two pointers at noon. The main and shadow vertex passes
// rotate them about their individual pivots from local solar time.
// A constant offset selects the minute hand without extra attributes.
inline void clockHands(Builder& b, Vec3 center, Vec3 face, double radius, uint32_t rgb) {
    Vec3 right = cross(up, face);
    for (bool minutes : {false, true}) {
        auto pivot = center + face * ((minutes ? .036 : .019) * radius);
        auto& mesh = b.meshes.back();
        double reach = (minutes ? .995 : .708) * radius;
        double width = (minutes ? .021 : .031) * radius;
        auto start = mesh.vertices.size();
        b.panel(pivot + up * (reach * .37), right * width, up * (reach * .45), {rgb, clockHand});
        b.quad(pivot + up * (reach * .37), pivot + up * (reach * .75) + right * (2.04 * width),
               pivot + up * reach, pivot + up * (reach * .75) - right * (2.04 * width), {rgb, clockHand});
        auto axis = b.rotate(right);
        auto origin = b.origin + b.rotate(pivot);
        for (size_t i = start; i < mesh.vertices.size(); ++i) {
            auto& v = mesh.vertices[i];
            v.u = float(dot(Vec3{v.x, v.y, v.z} - origin, axis));
            v.v = float(v.y - origin.y + (minutes ? 16. : 0.));
        }
    }
}
} // namespace frog::architecture
