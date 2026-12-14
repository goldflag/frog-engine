#pragma once
#include "mesh_builder.hpp"

namespace frog::architecture {
// banner.glsl identifies the back by its 16 m offset. Front-face spans
// stay below the shader's 8 m threshold.
inline void banner(Builder& b, Vec3 hoist, double width, double height, uint32_t tag = 0) {
    constexpr Vec3 inland{0, 0, 1}, east{1, 0, 0};
    // Both sides have outward winding. Store distance from the mast
    // and the original vertical coordinate for a shared wind response.
    auto& mesh = b.meshes.back();
    for (int side : {-1, 1}) {
        auto start = uint32_t(mesh.vertices.size());
        for (int j = 0; j <= 6; ++j)
            for (int i = 0; i <= 18; ++i) {
                double x = i / 18., y = j / 6.;
                b.vertex(hoist + east * (width * x) + up * (height * y), inland * side,
                         x * width + (side == -1 ? 16. : 0.), y * height, {0xffffff, fabric});
                mesh.vertices.back().material |= tag;
                if (i == 0 || j == 0)
                    continue;
                auto k = start + j * 19 + i;
                if (side == 1)
                    mesh.indices.insert(mesh.indices.end(), {k - 20, k - 19, k, k, k - 1, k - 20});
                else
                    mesh.indices.insert(mesh.indices.end(), {k, k - 19, k - 20, k - 20, k - 1, k});
            }
    }
}
} // namespace frog::architecture
