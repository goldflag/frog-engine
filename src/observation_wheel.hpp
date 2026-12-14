#pragma once
#include "landmarks.hpp"

namespace frog::observation {
// The upper material bits tag only the wheel's metal, glass and light strips.
// Their unused UV pair stores a radius vector in the wheel plane. All corners
// of a gondola share its pivot so that its floor stays horizontal.
inline constexpr uint32_t rim = 0x45590000u, capsule = 0x100u, fixed = 0x200u;
inline constexpr double bearing = 7.5, hub = 70.2, orbit = 62.63;
inline constexpr bool moving(uint32_t material) {
    return (material & 0xfffffe00u) == rim;
}

// CPU mirror of observation_wheel.glsl for ray picking at the displayed time.
struct Rotation {
    double c, s;
    explicit Rotation(double seconds) {
        double angle = std::fmod(seconds, 1800.) * (.2 * rad);
        c = std::cos(angle) - 1.;
        s = std::sin(angle);
    }
    Vec3 point(const LandmarkVertex& v) const {
        Vec3 p{v.x, v.y, v.z};
        if (!moving(v.material))
            return p;
        constexpr Vec3 south{-.13052619222005157, 0., .9914448613738104};
        return p + south * (c * v.u + s * v.v) + Vec3{0., c * v.v - s * v.u, 0.};
    }
};
} // namespace frog::observation
