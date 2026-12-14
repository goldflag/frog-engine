#include "world.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace frog {
namespace {
double dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Float4 pack(Vec3 v, double w) {
    return {float(v.x), float(v.y), float(v.z), float(w)};
}
Vec3 xyz(Float4 v) {
    return {v.x, v.y, v.z};
}
} // namespace
double length(Vec3 v) {
    return std::sqrt(dot(v, v));
}
Vec3 unit(Vec3 v) {
    return v * (1 / std::max(1e-15, length(v)));
}
Vec3 position(double lat, double lon, double h) {
    return {radius * std::cos(centerLat * rad) * (lon - centerLon) * rad, h,
            radius * (centerLat - lat) * rad};
}
double latitude(double z) {
    return centerLat - z / (radius * rad);
}
double longitude(double x) {
    return centerLon + x / (radius * std::cos(centerLat * rad) * rad);
}

double elevation(std::span<const uint16_t> h, double x, double z, double span) {
    if (h.size() != resolution * resolution)
        throw std::invalid_argument("Invalid elevation grid");
    auto texel = [span](double p) {
        return std::clamp((p / span + 0.5) * resolution - 0.5, 0., resolution - 1.);
    };
    const double tx = texel(x), tz = texel(z);
    const int i = std::min(int(tx), resolution - 2), j = std::min(int(tz), resolution - 2);
    auto row = [&](int y) {
        int p = y * resolution + i;
        return std::lerp(double(h[p]), double(h[p + 1]), tx - i);
    };
    return std::lerp(row(j), row(j + 1), tz - j);
}
Vec3 Camera::forward() const {
    return {std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}
Vec3 Camera::right() const {
    return {std::cos(yaw), 0, std::sin(yaw)};
}
Vec3 Camera::up() const {
    return {-std::sin(yaw) * std::sin(pitch), std::cos(pitch), std::cos(yaw) * std::sin(pitch)};
}
void Camera::aim(Vec3 target) {
    Vec3 d = target - eye;
    yaw = std::atan2(d.x, -d.z);
    pitch = std::atan2(d.y, std::hypot(d.x, d.z));
}
double Terrain::surface(double x, double z, double distance) const {
    auto smooth = [](double t) {
        t = std::clamp(t, 0., 1.);
        return t * t * (3 - 2 * t);
    };
    double weight = detail.empty() ? 0.
                                   : (1 - smooth((std::max(std::abs(x), std::abs(z)) - 9900.) / 2100.)) *
                                         (1 - smooth((distance - 9000.) / 11000.));
    if (weight == 0)
        return elevation(heights, x, z);
    double local = elevation(detail, x, z, detailExtent);
    if (weight == 1)
        return local;
    return std::lerp(elevation(heights, x, z), local, weight);
}

void Camera::constrain(Terrain terrain) {
    pitch = std::clamp(pitch, -89.8 * rad, 89.8 * rad);
    eye.x = std::clamp(eye.x, -flightBound, flightBound);
    eye.z = std::clamp(eye.z, -flightBound, flightBound);
    // Guard the nearby footprint as well as the point under the eye on steep slopes.
    double floor = terrain.surface(eye.x, eye.z);
    for (double x : {-12., 12.})
        for (double z : {-12., 12.})
            floor = std::max(floor, terrain.surface(eye.x + x, eye.z + z));
    eye.y = std::clamp(eye.y, floor + 16., 36000.);
}

std::optional<Orbit> Orbit::pick(const Camera& cam, Terrain terrain, double x, double y, double aspect) {
    const double t = std::tan(cam.fov * .5);
    const auto ray = unit(cam.forward() + cam.right() * (x * t * aspect) - cam.up() * (y * t));
    const double horizontal = std::hypot(ray.x, ray.z);
    // March on clicks only. Bend the ray by the same amount as the rendered chart,
    // then bisect the first crossing so the pivot does not shift as we dolly in.
    auto clearance = [&](double d) {
        Vec3 p = cam.eye + ray * d;
        double r = d * horizontal;
        return p.y + r * r / (2 * radius) - terrain.surface(p.x, p.z, r);
    };
    double lo = 0;
    while (lo < 145000.) {
        double hi = lo + std::clamp(lo * .00065, 2., 16.);
        Vec3 p = cam.eye + ray * hi;
        if (std::max(std::abs(p.x), std::abs(p.z)) > flightBound || (ray.y >= 0 && p.y > maxRelief))
            break;
        if (clearance(hi) > 0) {
            lo = hi;
            continue;
        }
        for (int i = 0; i < 18; ++i) {
            double mid = (lo + hi) * .5;
            if (clearance(mid) > 0)
                lo = mid;
            else
                hi = mid;
        }
        p = cam.eye + ray * hi;
        p.y = terrain.surface(p.x, p.z, hi * horizontal);
        return Orbit{p, std::atan2(ray.x, -ray.z), std::atan2(ray.y, horizontal), hi, hi};
    }
    return std::nullopt;
}

void Orbit::drag(double dx, double dy) {
    yaw -= dx * .005;
    pitch = std::clamp(pitch + dy * .005, -89.8 * rad, 89.8 * rad);
}
void Orbit::scroll(double amount) {
    goal = std::clamp(goal * std::exp(-.15 * amount), 30., 140000.);
}
void Orbit::apply(Camera& cam, Terrain terrain, double dt) {
    range = std::lerp(range, goal, 1. - std::exp(-dt * 10.));
    cam.yaw = yaw;
    cam.pitch = pitch;
    Vec3 offset = cam.forward() * range;
    cam.eye = focus - offset;
    cam.eye.y -= (offset.x * offset.x + offset.z * offset.z) / (2 * radius);
    cam.constrain(terrain);
    // Terrain clearance and chart limits can override the desired camera pose.
    // Keep the selected point centred even when the camera skims a ridge.
    auto target = focus;
    auto delta = focus - cam.eye;
    double dist = std::hypot(delta.x, delta.z);
    target.y = terrain.surface(focus.x, focus.z, dist) - dist * dist / (2 * radius);
    if (dist > 1e-6)
        cam.aim(target);
}
Camera tour(int preset, double seconds) {
    const double a = seconds * (2 * rad), c = std::cos(a), s = std::sin(a);
    Camera cam{};
    switch (preset) {
    case 2:
        cam.eye = {5735 + 3350 * s, 4250 - 390 * s, 8500 + 2450 * c};
        cam.aim({3824, 2685, 5560});
        cam.fov = 54 * rad;
        break;
    case 3:
        cam.eye = {14000 * c, 23600 + 5400 * s, 22000 * s + 16000};
        cam.aim({0, 2100, -5500});
        cam.fov = 67 * rad;
        cam.pitch = -19 * rad;
        break;
    case 4:
        cam.eye = {-300 + 3600 * s, 5100 - 520 * s, 700 + 3100 * (c - 1)};
        cam.aim({-27000, 4000, -8700});
        break;
    default:
        cam.eye = {-1450 + 4500 * s, 3550 - 310 * s, -8550 - 2450 * c};
        cam.aim({405, 2990, -3058});
        cam.fov = 55 * rad;
    }
    return cam;
}

Vec3 sunlight(double hour) {
    // Midsummer, apparent local solar time. Rotate from equatorial into east/up/south.
    double angle = (hour - 12) * 15 * rad, lat = centerLat * rad, dec = 23.44 * rad;
    double noon = std::cos(dec) * std::cos(angle);
    return {-std::cos(dec) * std::sin(angle), std::sin(lat) * std::sin(dec) + std::cos(lat) * noon,
            std::sin(lat) * noon - std::cos(lat) * std::sin(dec)};
}

Frame frameOf(const Camera& cam, uint32_t w, uint32_t h, double seconds, double hour, float exposure,
              int debug) {
    if (!w || !h)
        throw std::invalid_argument("Empty frame");
    Vec3 r = cam.right(), u = cam.up(), f = cam.forward();
    double ty = std::tan(cam.fov * .5), tx = ty * w / h;
    constexpr double nearZ = 0.5, farZ = 450000.;
    // Directly below the camera, even the highest summit is at least this far away.
    // Below the chart ceiling, keep all levels for close passes and cliff faces.
    const double mpp = std::max(cam.eye.y - maxRelief, 0.) * 2 * ty / h;
    // Column-major, camera-relative, right-handed, reversed Z in [0,1]. Vulkan Y points down.
    double a = -nearZ / (farZ - nearZ), b = nearZ * farZ / (farZ - nearZ);
    return {{float(r.x / tx), float(-u.x / ty), float(f.x * a), float(f.x), float(r.y / tx), float(-u.y / ty),
             float(f.y * a), float(f.y), float(r.z / tx), float(-u.z / ty), float(f.z * a), float(f.z), 0, 0,
             float(b), 0},
            pack(cam.eye, 0),
            pack(r, tx),
            pack(u, ty),
            pack(f, seconds),
            pack(sunlight(hour), exposure),
            {float(w), float(h), float(mpp), float(nearZ)},
            {extent, float(1 / radius), float(resolution), float(debug)}};
}

std::vector<Patch> visiblePatches(const Frame& frame, bool cull) {
    std::vector<Patch> result;
    result.reserve(maxPatches);
    const Vec3 e = xyz(frame.eye), f = xyz(frame.forwardTime), r = xyz(frame.rightTan), u = xyz(frame.upTan);
    const Vec3 x = f * frame.rightTan.w, y = f * frame.upTan.w;
    const std::array<Vec3, 5> planes = {x + r, x - r, y + u, y - u, f};
    // The vertex shader has collapsed an entire ring onto its parent when
    // one cell subtends at most one pixel. Fill the first remaining ring.
    int first = 0;
    while (first + 1 < levels && finestStep * (1 << first) <= frame.viewport.z)
        ++first;
    for (int k = first; k < levels; ++k) {
        const double step = finestStep * (1 << k);
        const double x0 = std::floor(e.x / step) * step - e.x, z0 = std::floor(e.z / step) * step - e.z;
        for (int j = -4; j < 4; ++j)
            for (int i = -4; i < 4; ++i) {
                if (k != first && i >= -2 && i < 2 && j >= -2 && j < 2)
                    continue;
                if (cull) {
                    // Include morphing edge vertices, relief, and curvature at the outer corner.
                    const double half = step * (patchSide * .5 + 1.);
                    const double dx = x0 + (i + 0.5) * patchSide * step,
                                 dz = z0 + (j + 0.5) * patchSide * step;
                    // Entire patches beyond the map shade to the same sky as the
                    // background pass. Retain them for the LOD visualisation.
                    if (frame.world.w != 1 &&
                        std::max(std::abs(dx + e.x), std::abs(dz + e.z)) > extent * .5 + half)
                        continue;
                    const double farX = std::abs(dx) + half, farZ = std::abs(dz) + half;
                    const double low = -e.y - (farX * farX + farZ * farZ) / (2 * radius),
                                 high = maxRelief - e.y;
                    bool hidden = false;
                    for (Vec3 plane : planes) {
                        const double support = plane.x * dx + plane.z * dz +
                                               half * (std::abs(plane.x) + std::abs(plane.z)) +
                                               plane.y * (plane.y > 0 ? high : low);
                        if (support < 0) {
                            hidden = true;
                            break;
                        }
                    }
                    if (hidden)
                        continue;
                }
                result.push_back({float(i * patchSide), float(j * patchSide), float(step), float(k)});
            }
    }
    return result;
}
std::vector<uint16_t> patchIndices() {
    std::vector<uint16_t> v;
    v.reserve(patchSide * patchSide * 6);
    for (int z = 0; z < patchSide; ++z)
        for (int x = 0; x < patchSide; ++x) {
            int p = z * (patchSide + 1) + x, q = p + patchSide + 1;
            for (int i : {p, q, p + 1, p + 1, q, q + 1})
                v.push_back(uint16_t(i));
        }
    return v;
}
} // namespace frog
