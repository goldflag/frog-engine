#pragma once
#include "mesh_builder.hpp"

namespace frog::architecture {
// Ballistic ribbon between a lip and a lower basin. Lift is the ordinate
// of a quadratic arc at midspan above the straight chord. For a horizontal
// launch use a quarter of the drop. Move a complete ribbon in the vertex
// stage, keeping the reflected and shadow silhouettes in step.
inline void cascade(Builder& b, Vec3 lip, Vec3 pool, double lift, double width, uint8_t phase, int spans = 7,
                    uint32_t color = 0xc2d6d2) {
    if (spans < 1 || width <= 0. || pool.y >= lip.y)
        return;
    auto delta = pool - lip;
    auto tangent = cross(up, delta);
    auto side = length(tangent) < .001 ? Vec3{1., 0., 0.} : unit(tangent);
    auto& mesh = b.meshes.back();
    Paint spray{uint32_t(phase) << 24u | (color & 0xffffffu), fallingWater};
    for (int j = 0; j <= spans; ++j) {
        double u = double(j) / spans;
        Vec3 center = lip + delta * u + up * (4. * lift * u * (1. - u));
        Vec3 path = delta + up * (4. * lift * (1. - 2. * u));
        Vec3 n = unit(cross(side, length(path) < .001 ? delta : path));
        double reach = (.5 - .13 * u + .28 * u * u) * width;
        double v = u * u * length(delta);
        auto k = uint32_t(mesh.vertices.size());
        b.vertex(center - side * reach, n, 0., v, spray);
        b.vertex(center + side * reach, n, width, v, spray);
        if (j)
            mesh.indices.insert(mesh.indices.end(), {k - 2, k - 1, k, k, k - 1, k + 1});
    }
}
} // namespace frog::architecture
