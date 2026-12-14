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
double zoomDistance(double range, double goal, double dt) {
    // Exponential decay in log space gives the same response at either
    // end of the zoom and composes exactly across successive frames.
    if (std::abs(range - goal) < 1.e-10 * range)
        return goal;
    return std::exp(std::lerp(std::log(range), std::log(goal), -std::expm1(-dt * 14.)));
}
// A vertical lift by the flight collision guard would break the cursor
// lock on a steep slope. When zooming in, stop at the last safe point
// along the zoom instead. Retain the nominal geometry when panning onto
// a ridge, so a clearance correction cannot accumulate every frame.
template <class Pose>
double fitZoom(Camera& cam, Terrain terrain, double previous, double desired, Pose pose) {
    auto safe = [&](double d) {
        pose(d);
        const double height = length(cam.eye);
        cam.constrain(terrain);
        return length(cam.eye) <= height + .000001;
    };
    if (safe(desired) || desired >= previous)
        return desired;
    if (!safe(previous)) {
        safe(desired);
        return desired;
    }
    for (int i = 0; i < 14 && previous - desired > .0001; ++i) {
        double middle = .5 * (desired + previous);
        if (safe(middle))
            previous = middle;
        else
            desired = middle;
    }
    safe(previous);
    return previous;
}

// Distance along a ray to a sphere of radius r, given eye radius h and
// local direction cosine y. Rationalize the root for short street views.
double shell(double h, double r, double y) {
    const double b = -h * y, c = (h - r) * (h + r);
    const double d = std::sqrt(std::max(0., b * b - c));
    return c / (b + std::copysign(d, b));
}
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

// Move the eye on its sphere so that the local east/up/south vector n
// reaches the grabbed point. Away from a pole there is a unique solution
// preserving the compass. At a pole some points are unreachable at fixed
// heading, so transport the entire camera along the shortest spherical arc.
void align(Camera& cam, Geo origin, Geo anchor, Vec3 n, double altitude) {
    auto start = tangent(origin);
    auto to = tangent(anchor).up;
    double east = std::cos(anchor.lat * rad);
    // The meridian can swing by 180 degrees in a single pixel near the
    // pole. Ease out of north lock as the initial or final eye offset
    // approaches the anchor's distance to the nearest pole.
    double offset = std::max(length(cross(start.up, to)), std::hypot(n.x, n.z));
    double lock = (1. - smooth(.5 * east, east, offset)) * (1. - smooth(70., 85., std::abs(anchor.lat)));
    if (lock > 0.) {
        // q is the component in the camera meridian. Retain its precision
        // near vertical at high latitudes by using cos(latitude) directly.
        double q = std::sqrt(std::max(0., east * east - n.x * n.x));
        double lat = std::atan2(std::sin(anchor.lat * rad), q) + std::atan2(n.z, n.y);
        double lon = anchor.lon - std::atan2(n.x, q) / rad;
        cam.eye = position(lat / rad, lon, altitude);
    }
    if (lock == 1.)
        return;
    auto from = start.world(n);
    auto axis = cross(from, to);
    auto carry = [&](Vec3 p) {
        auto turn = cross(axis, p);
        return p + turn + cross(axis, turn) * (1. / (1. + dot(from, to)));
    };
    Vec3 up = carry(start.up), right = carry(start.world(localRight(cam.yaw)));
    if (lock > 0.) {
        // Blend the two orientations about the selected point itself,
        // preserving the exact cursor hit even while crossing a polar cap.
        Vec3 expected = cam.right();
        double angle = std::atan2(dot(to, cross(right, expected)),
                                  dot(right, expected) - dot(to, right) * dot(to, expected));
        angle *= lock;
        auto rotate = [&](Vec3 p) {
            return p * std::cos(angle) + cross(to, p) * std::sin(angle) +
                   to * (dot(to, p) * (1. - std::cos(angle)));
        };
        up = rotate(up);
        right = rotate(right);
    }
    cam.eye = unit(up) * (radius + altitude);
    auto axes = tangent(geographic(cam.eye));
    cam.yaw = std::atan2(dot(right, axes.south), dot(right, axes.east));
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

std::optional<Orbit> Orbit::pick(const Camera& cam, Terrain terrain, double x, double y, double aspect,
                                 bool includeObjects) {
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
    auto solid = terrain.objects && includeObjects ? terrain.objects->intersect(cam.eye, ray) : std::nullopt;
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

void MapAnchor::grab(const Camera& cam, Terrain terrain, double u, double v, double ratio) {
    move(u, v, ratio);
    origin = geographic(cam.eye);
    bearing = cam.yaw;
    // Ignore roofs, retaining the terrain layer's river and bridge corrections.
    if (auto hit = Orbit::pick(cam, terrain, u, v, ratio, false))
        anchor = geographic(hit->focus);
    else
        anchor.reset();
}
Globe::Globe(const Camera& cam) : altitude(geographic(cam.eye).alt), goal(altitude) {
}
void Globe::zoom(const Camera& cam, Terrain terrain, double u, double v, double ratio, double amount) {
    grab(cam, terrain, u, v, ratio);
    const double floor = anchor ? anchor->alt : terrain.surface(geographic(cam.eye));
    double h = std::max(20., goal - floor);
    goal = std::clamp(floor + h * std::exp(-wheelGain * amount), floor + 20., maxAltitude);
}
void MapAnchor::move(double u, double v, double ratio) {
    x = u;
    y = v;
    aspect = ratio;
}
double MapAnchor::terrainChange(Terrain terrain, const Camera& cam) {
    // While higher-resolution pages arrive, translate the zoom range with
    // the anchor's terrain elevation so it stays under the selected pixel.
    if (anchor) {
        auto point = position(anchor->lat, anchor->lon, anchor->alt);
        double h = terrain.surface(*anchor, length(cam.eye - point));
        if (std::abs(h - anchor->alt) > .01) {
            double adjustment = h - anchor->alt;
            anchor->alt = h;
            return adjustment;
        }
    }
    return 0.;
}
void MapAnchor::place(Camera& cam, double altitude) const {
    if (anchor) {
        cam.yaw = bearing;
        const double scale = std::tan(cam.fov * .5);
        Vec3 ray = unit(localForward(bearing, cam.pitch) + localRight(bearing) * (x * scale * aspect) -
                        localUp(bearing, cam.pitch) * (y * scale));
        double h = radius + altitude, r = radius + anchor->alt;
        // At a fixed camera height and attitude, the cursor maps to a
        // fixed point n on the sphere in camera-local east/up/south axes.
        // Solve for the eye latitude and longitude which put n at the
        // grabbed world point. Clamp drags outside the visible limb.
        double sine = std::hypot(ray.x, ray.z);
        if (h > r && (sine > r / h || ray.y > 0.)) {
            double limit = r / h;
            const double ratio = limit / std::max(1e-12, sine);
            ray = {ray.x * ratio, -std::sqrt(std::max(0., 1. - limit * limit)), ray.z * ratio};
        }
        double d = h == r ? 0. : shell(h, r, ray.y);
        if (d < 0.)
            d = 0.;
        auto n = (Vec3{0, h, 0} + ray * d) * (1. / r);
        align(cam, origin, *anchor, n, altitude);
    } else
        cam.eye = unit(cam.eye) * (radius + altitude);
}
void Globe::apply(Camera& cam, Terrain terrain, double dt) {
    double adjustment = terrainChange(terrain, cam);
    double ground = anchor ? anchor->alt : 0.;
    goal = std::clamp(goal + adjustment, ground + 16., maxAltitude);
    altitude += adjustment;
    double desired = ground + zoomDistance(std::max(1., altitude - ground), goal - ground, dt);
    cam.pitch = -90. * rad;
    altitude = fitZoom(cam, terrain, altitude, desired, [&](double h) { place(cam, h); });
    if (altitude != desired)
        goal = altitude;
    if (!anchor)
        altitude = geographic(cam.eye).alt;
}
void Orbit::rebase(const Camera& cam, Geo anchor) {
    // Use the sphere at the altitude of the selected point as the zoom
    // datum. On a mountain it can be very different from the centre ray's
    // old elevation. Recompute the pivot without moving the camera.
    double r = radius + anchor.alt, h = length(cam.eye);
    if (h <= r || cam.pitch >= 0. || h * std::cos(cam.pitch) >= r)
        return;
    double distance = shell(h, r, std::sin(cam.pitch));
    goal = std::min(distance * (goal / range), maxAltitude);
    range = distance;
    focus = cam.eye + cam.forward() * range;
    auto direction = tangent(geographic(focus)).local(cam.forward());
    pitch = elevationAngle(direction);
    yaw = std::hypot(direction.x, direction.z) > 1e-8 ? heading(direction) : cam.yaw;
    object.reset();
}
void Orbit::applyMap(Camera& cam, Terrain terrain, MapAnchor& pointer, double dt) {
    double desired = zoomDistance(range, goal, dt);
    auto at = geographic(focus);
    if (pointer.anchor) {
        // The eye, pivot and planet centre form a triangle. Maintaining
        // its angle at the pivot keeps the requested tilt as we approach
        // the ground, and automatically flattens the view from space.
        const double r = radius + at.alt + pointer.terrainChange(terrain, cam);
        range = fitZoom(cam, terrain, range, desired, [&](double d) {
            const double vertical = d - r * std::sin(pitch), along = r * std::cos(pitch);
            cam.pitch = -std::atan2(vertical, along);
            pointer.place(cam, std::hypot(along, vertical) - radius);
            focus = cam.eye + cam.forward() * d;
        });
        if (range != desired)
            goal = range;
        auto direction = tangent(geographic(focus)).local(cam.forward());
        yaw = std::hypot(direction.x, direction.z) > 1.e-8 ? heading(direction) : cam.yaw;
    } else {
        // A turn uses an actual pivot, including the height of a picked
        // building when the user came from an explicit object orbit.
        range = desired;
        auto axes = tangent(at);
        if (!object)
            focus = axes.up * (radius + terrain.surface(at, range));
        cam.eye = focus - axes.world(localForward(yaw, pitch)) * range;
        cam.yaw = yaw;
        cam.constrain(terrain);
        cam.aim(focus);
    }
}
} // namespace frog
