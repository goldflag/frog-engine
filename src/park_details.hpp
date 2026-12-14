#pragma once
#include "mesh_builder.hpp"
#include <algorithm>
#include <cmath>
namespace frog::park {
using namespace architecture;
inline constexpr Vec3 east{1, 0, 0}, south{0, 0, 1};
inline constexpr Paint cream{0xe4dac0, steel}, ivory{0xf6eed4, steel}, undercoat{0x999181, steel},
    charcoal{0x363c3f, steel}, bronze{0x445048, steel}, leaf{0x526834}, mortar{0x756d5e},
    brownstone{0x967356, ashlar}, stone{0xb69a74, ashlar}, sandstone{0xcaa97b}, chiselled{0xe2c69e},
    weatherStone{0xa2917d, weathered}, granite{0x88827a, weathered};
struct Grain {
    uint32_t state;
    double operator()() {
        state = state * 1664525u + 1013904223u;
        return double(state >> 8) * (1. / 16777216.);
    }
};
inline Paint tint(Paint p, double w) {
    auto v = [&](int shift) {
        return uint32_t(std::clamp(((p.rgb >> shift) & 255u) * w + .5, 0., 255.)) << shift;
    };
    return {(p.rgb & 0xff000000u) | v(16) | v(8) | v(0), p.finish};
}
// A vertical section bounded by two stations. Adjacent sections
// meet exactly, including across changes of slope.
inline void strip(Builder& b, double x, double w, double z0, double z1, double a, double c, double height,
                  Paint p) {
    Vec3 tl{x - w * .5, a, z0}, tr{x - w * .5, c, z1}, dx = east * w, dy = up * height;
    b.quad(tl, tr, tr + dx, tl + dx, p);
    b.quad(tl - dy, tl + dx - dy, tr + dx - dy, tr - dy, p);
    b.quad(tl, tl - dy, tr - dy, tr, p);
    b.quad(tl + dx, tr + dx, tr + dx - dy, tl + dx - dy, p);
}
struct Profile {
    double radius, height;
};
inline void turn(Builder& b, Vec3 at, Paint p, std::initializer_list<Profile> shape, int steps = 12) {
    auto prev = *shape.begin();
    for (auto n = shape.begin() + 1; n != shape.end(); ++n) {
        for (int i = 0; i < steps; i++) {
            auto u = ring(2 * pi * i / steps), v = ring(2 * pi * (i + 1) / steps);
            auto a = at + up * prev.height, c = at + up * n->height;
            b.quad(a + u * prev.radius, a + v * prev.radius, c + v * n->radius, c + u * n->radius, p);
        }
        prev = *n;
    }
}

void fountain(Builder&);
void terrace(Builder&);
void boathouse(Builder&);
std::optional<double> terraceWalk(double x, double z);
std::optional<double> boathouseWalk(double x, double z);
} // namespace frog::park
