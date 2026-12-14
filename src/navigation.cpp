#include "world.hpp"
#include <algorithm>

namespace frog {
namespace {
Vec3 localForward(double yaw, double pitch) {
    return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}
Vec3 localRight(double yaw) {
    return {std::cos(yaw), 0, std::sin(yaw)};
}
Vec3 localUp(double yaw, double pitch) {
    return {-std::sin(yaw) * std::sin(pitch), std::cos(pitch), std::cos(yaw) * std::sin(pitch)};
}
double heading(Vec3 dir) {
    return std::atan2(dir.x, -dir.z);
}
double elevationAngle(Vec3 dir) {
    return std::atan2(dir.y, std::hypot(dir.x, dir.z));
}
} // namespace
Vec3 Camera::forward() const {
    return tangent(geographic(eye)).world(localForward(yaw, pitch));
}
Vec3 Camera::right() const {
    return tangent(geographic(eye)).world(localRight(yaw));
}
Vec3 Camera::up() const {
    return tangent(geographic(eye)).world(localUp(yaw, pitch));
}
Vec3 Camera::ray(double x, double y, double aspect) const {
    const double t = std::tan(fov * .5);
    return unit(forward() + right() * (t * x * aspect) - up() * (t * y));
}
void Camera::aim(Vec3 target) {
    auto d = tangent(geographic(eye)).local(target - eye);
    if (std::hypot(d.x, d.z) > 1e-7)
        yaw = heading(d);
    pitch = elevationAngle(d);
}
void Camera::constrain(Terrain terrain) {
    pitch = std::clamp(pitch, -90 * rad, 90 * rad);
    auto g = geographic(eye);
    if (g.alt > maxAltitude)
        eye = unit(eye) * (radius + maxAltitude);
    if (g.alt > maxRelief + 50.)
        return;
    // Check the lens footprint to keep the near plane clear of steep slopes.
    auto axes = tangent(g);
    double floor = terrain.surface(g);
    for (double x : {-12., 12.})
        for (double z : {-12., 12.})
            floor = std::max(floor, terrain.surface(geographic(eye + axes.east * x + axes.south * z)));
    if (g.alt < floor + 16.)
        eye = axes.up * (radius + floor + 16.);
}

std::optional<Orbit> Orbit::pick(const Camera& cam, Terrain terrain, double x, double y, double aspect) {
    const auto ray = cam.ray(x, y, aspect);
    // Intersect the shell of possible terrain before marching. Rays from orbit
    // skip millions of metres of empty space. Test grazing rays up to the limb.
    const double toward = -dot(ray, cam.eye);
    const double r = radius + maxRelief;
    const double disc = toward * toward + r * r - dot(cam.eye, cam.eye);
    if (disc < 0 || toward + std::sqrt(disc) < 0)
        return std::nullopt;
    auto picked = [&](double distance, std::optional<ObjectHit> hit = {}) {
        Vec3 focus = cam.eye + ray * distance;
        auto d = tangent(geographic(focus)).local(ray);
        return Orbit{
            focus, std::hypot(d.x, d.z) > 1e-8 ? heading(d) : cam.yaw, elevationAngle(d), distance, distance,
            hit};
    };
    auto solid = terrain.objects ? terrain.objects->intersect(cam.eye, ray) : std::nullopt;
    double lo = std::max(0., toward - std::sqrt(disc));
    double end = std::min(toward + std::sqrt(disc), std::max(toward, 0.) + 450000.);
    if (solid)
        end = std::min(end, solid->distance);
    auto clearance = [&](double t) {
        auto p = geographic(cam.eye + ray * t);
        return p.alt - terrain.surface(p, t);
    };
    double gap = clearance(lo);
    for (int i = 0; i < 10000 && lo < end; ++i) {
        const double grain = std::clamp(lo * .00065, 2., 130.);
        const double hiBound = std::clamp(lo * .008, 32., 1500.);
        double hi = std::min(end, lo + std::clamp(gap * .21, grain, hiBound));
        gap = clearance(hi);
        if (gap > 0.) {
            lo = hi;
            continue;
        }
        for (int k = 0; k < 24; ++k) {
            double mid = (lo + hi) * .5;
            if (clearance(mid) > 0.)
                lo = mid;
            else
                hi = mid;
        }
        return picked(hi);
    }
    if (solid)
        return picked(solid->distance, solid);
    return std::nullopt;
}
void Orbit::drag(double dx, double dy) {
    yaw -= dx * .005;
    pitch = std::clamp(pitch + dy * .005, -90. * rad, 45. * rad);
}
void Orbit::scroll(double amount) {
    goal = std::clamp(goal * std::exp(-.18 * amount), 30., maxAltitude);
}
void Orbit::apply(Camera& cam, Terrain terrain, double dt) {
    range = std::lerp(range, goal, 1. - std::exp(-dt * 10.));
    auto at = geographic(focus);
    auto basis = tangent(at);
    // Lift the flight camera above the horizon as the focus recedes.
    double tilt = std::lerp(pitch, std::min(pitch, -12. * rad), smooth(25000., 650000., range));
    auto target = object ? focus : basis.up * (radius + terrain.surface(at, range));
    cam.eye = target - basis.world(localForward(yaw, tilt)) * range;
    cam.yaw = yaw;
    cam.constrain(terrain);
    cam.aim(target);
}

Globe::Globe(const Camera& cam) : altitude(geographic(cam.eye).alt), goal(altitude) {
}
void Globe::grab(const Camera& cam, Terrain terrain, double u, double v, double ratio) {
    move(u, v, ratio);
    // Map panning follows the ground, even when a roof crosses the pointer.
    terrain.objects = nullptr;
    if (auto hit = Orbit::pick(cam, terrain, u, v, ratio))
        anchor = geographic(hit->focus);
    else
        anchor.reset();
}
void Globe::zoom(const Camera& cam, Terrain terrain, double u, double v, double ratio, double amount) {
    grab(cam, terrain, u, v, ratio);
    const double floor = anchor ? anchor->alt : terrain.surface(geographic(cam.eye));
    double h = std::max(20., goal - floor);
    goal = std::clamp(floor + h * std::exp(-.21 * amount), floor + 20., maxAltitude);
}
void Globe::move(double u, double v, double ratio) {
    x = u;
    y = v;
    aspect = ratio;
}
void Globe::apply(Camera& cam, Terrain terrain, double dt) {
    // Smooth in log distance. A fixed wheel gesture has the same visual scale
    // at a mountain and at the planet. Keep north up across the antimeridian.
    // While higher-resolution pages arrive, translate the zoom range with
    // the anchor's terrain elevation so it stays under the selected pixel.
    if (anchor) {
        double h = terrain.surface(*anchor, std::max(0., altitude - anchor->alt));
        if (std::abs(h - anchor->alt) > .01) {
            double adjustment = h - anchor->alt;
            goal = std::clamp(goal + adjustment, h + 16., maxAltitude);
            altitude = std::clamp(altitude + adjustment, h + 16., maxAltitude);
            anchor->alt = h;
        }
    }
    double ground = anchor ? anchor->alt : 0.;
    altitude = ground + std::exp(std::lerp(std::log(std::max(1., altitude - ground)),
                                           std::log(std::max(1., goal - ground)), 1. - std::exp(-dt * 14.)));
    auto g = geographic(cam.eye);
    if (anchor) {
        const double t = std::tan(cam.fov * .5);
        Vec3 ray = unit(Vec3{x * t * aspect, -1., y * t});
        double h = radius + altitude, r = radius + anchor->alt;
        // Solve for the north-up camera longitude and latitude whose screen ray
        // passes through the stored ECEF point. Clamp drags outside the limb.
        double sine = std::hypot(ray.x, ray.z);
        if (sine > r / h) {
            double limit = r / h;
            ray = {ray.x * limit / sine, -std::sqrt(std::max(0., 1. - limit * limit)), ray.z * limit / sine};
        }
        const double b = -h * ray.y, c = (h - r) * (h + r);
        double d = c / (b + std::sqrt(std::max(0., b * b - c)));
        auto n = (Vec3{0, h, 0} + ray * d) * (1. / r);
        double lat = std::asin(std::clamp(std::sin(anchor->lat * rad) / std::max(1e-10, std::hypot(n.y, n.z)),
                                          -1., 1.)) +
                     std::atan2(n.z, n.y);
        lat = std::clamp(lat, -89.99999 * rad, 89.99999 * rad);
        g.lat = lat / rad;
        g.lon = anchor->lon - std::atan2(n.x, n.y * std::cos(lat) + n.z * std::sin(lat)) / rad;
    }
    cam.eye = position(g.lat, g.lon, altitude);
    cam.yaw = 0.;
    cam.pitch = -90. * rad;
    cam.constrain(terrain);
    altitude = geographic(cam.eye).alt;
}
} // namespace frog
