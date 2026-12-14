#include "world.hpp"
#include "bay_flight.hpp"
#include <algorithm>
#include <stdexcept>

namespace frog {
namespace {
Float4 pack(Vec3 v, double w) {
    return {float(v.x), float(v.y), float(v.z), float(w)};
}
Vec3 xyz(Float4 v) {
    return {v.x, v.y, v.z};
}
Camera descent(double seconds) {
    if (seconds >= descentSeconds)
        return tour(1, seconds - descentSeconds);
    auto last = tour(1, 0.);
    auto target = fromChart({405, 2990, -3058});
    auto dg = geographic(target);
    auto end = tangent(dg).local(last.eye - target);
    auto a = tour(5, 0);
    auto start = geographic(a.eye);
    // Travel in logarithmic range to preserve a sense of motion over six orders
    // of scale. Move the focus to the summit before tipping toward the horizon.
    double u = std::clamp(seconds / descentSeconds, 0., 1.);
    double sweep = smooth(0., .37, u);
    Geo focus{std::lerp(start.lat, dg.lat, sweep), std::lerp(start.lon, dg.lon, sweep), dg.alt * sweep};
    double range = std::exp(std::lerp(std::log(start.alt), std::log(length(end)), smooth(0., 1., u)));
    double yaw = std::atan2(-end.x, end.z) * smooth(.02, .68, u);
    double out = std::acos(std::clamp(end.y / length(end), -1., 1.)) * smooth(.53, 1., u);
    Vec3 delta = {-std::sin(yaw) * std::sin(out), std::cos(out), std::cos(yaw) * std::sin(out)};
    auto point = position(focus.lat, focus.lon, focus.alt);
    Camera cam{point + tangent(focus).world(delta) * range, yaw, -90 * rad,
               std::lerp(a.fov, last.fov, sweep)};
    cam.aim(point);
    return cam;
}
} // namespace
Camera tour(int preset, double seconds) {
    auto angle = seconds * (2 * rad), c = std::cos(angle), s = std::sin(angle);
    Camera cam{};
    if (preset == 0)
        return bayFlight(seconds);
    if (preset == 5)
        return {position(29, 13, 15700000), 0, -90 * rad, 44 * rad};
    if (preset == 6)
        return descent(seconds);
    if (preset == 7) {
        // A single flight across the edge of the original map into Lombardy.
        double u = std::clamp(seconds / traverseSeconds, 0., 1.);
        auto at = [](double t) {
            return position(std::lerp(46.69, 45.42, t), std::lerp(7.93, 9.25, t),
                            6800 + 3300 * std::sin(180 * rad * t));
        };
        cam.eye = at(u);
        cam.aim(at(u + .025));
        cam.pitch = (-17 - 19 * smooth(.36, .96, u)) * rad;
        return cam;
    }
    if (preset == 8)
        return {position(42.0 + 4. * s, 9.5 + 20. * s, 6300000. + 1250000. * (c - 1.)), -8 * rad, -81 * rad,
                53 * rad};
    if (preset == 9) {
        // This circuit uses only the ordinary global page cache, independent
        // of the Swiss terrain layers. Offset from the summit in metres.
        constexpr Geo summit{35.361, 138.727, 3330.};
        auto focus = position(summit.lat, summit.lon, summit.alt);
        double range = 7900. + 2120. * c;
        auto local = Vec3{range * s, 2220. + 1020. * c - 510. * s, range * c};
        cam.eye = focus + tangent(summit).world(local);
        cam.aim(focus);
        cam.pitch += 2. * rad;
        cam.fov = 50. * rad;
        return cam;
    }
    switch (preset) {
    case 2:
        cam.eye = fromChart({5735 + 3350 * s, 4250 - 390 * s, 8500 + 2450 * c});
        cam.aim(fromChart({3824, 2685, 5560}));
        cam.fov = 54 * rad;
        break;
    case 3:
        cam.eye = fromChart({14000 * c, 23600 + 5400 * s, 22000 * s + 16000});
        cam.aim(fromChart({0, 2100, -5500}));
        cam.fov = 67 * rad;
        cam.pitch = -19 * rad;
        break;
    case 4:
        cam.eye = fromChart({-300 + 3600 * s, 5100 - 520 * s, 700 + 3100 * (c - 1)});
        cam.aim(fromChart({-27000, 4000, -8700}));
        break;
    default:
        cam.eye = fromChart({-1450 + 4500 * s, 3550 - 310 * s, -8550 - 2450 * c});
        cam.aim(fromChart({405, 2990, -3058}));
        cam.fov = 55 * rad;
    }
    return cam;
}
Vec3 sunlight(double hour) {
    // June solstice. The sun is fixed in ECEF for a fixed clock, even while
    // dragging across time zones. The clock is referenced to the Alps at 8°E.
    return tangent({23.44, centerLon - (hour - 12.) * 15., 0}).up;
}
Frame frameOf(const Camera& cam, uint32_t w, uint32_t h, double seconds, double hour, float exposure,
              int debug) {
    if (!w || !h)
        throw std::invalid_argument("Empty frame");
    auto g = geographic(cam.eye);
    auto basis = tangent(g);
    Vec3 r = basis.local(cam.right()), u = basis.local(cam.up()), f = basis.local(cam.forward());
    const double ty = std::tan(cam.fov * .5), tx = ty * w / h;
    constexpr double nearZ = .5, farZ = 75000000.;
    const double mpp = std::max(g.alt - maxRelief, 0.) * 2 * ty / h;
    double a = -nearZ / (farZ - nearZ), b = nearZ * farZ / (farZ - nearZ);
    double lat = g.lat * rad, px = g.lon / 360. + .5, py = .5 - g.lat / 180.;
    double mx = px * 8192.,
           my = (.5 -
                 std::asinh(std::tan(std::clamp(lat, -85.05112878 * rad, 85.05112878 * rad))) / (360 * rad)) *
                8192.;
    Vec3 p = chart(g);
    // Phase is periodic at twice the largest spacing. Reducing in double keeps
    // metre-scale geometry stable in all hemispheres before casting to floats.
    constexpr double period = finestStep * (1 << levels);
    auto origin = basis.up * radius;
    auto local = [](Geo g, double lat, double lon, float site) {
        double scale = radius * std::cos(lat * rad);
        return Float4{float(scale * rad * (g.lon - lon)), float(radius * rad * (lat - g.lat)), float(scale),
                      site};
    };
    Float4 bay = local(g, bayLat, bayLon, 0.f);
    Float4 site = local(g, bayLat, bayLon, 1.f);
    for (auto candidate : {local(g, centerLat, centerLon, 2.f), local(g, fujiLat, fujiLon, 3.f)})
        if (std::hypot(candidate.x, candidate.y) < std::hypot(site.x, site.y))
            site = candidate;
    if (std::max(std::abs(site.x), std::abs(site.y)) > 42000. || g.alt > 36000.)
        site.w = 0;
    return {{float(r.x / tx), float(-u.x / ty), float(f.x * a), float(f.x), float(r.y / tx), float(-u.y / ty),
             float(f.y * a), float(f.y), float(r.z / tx), float(-u.z / ty), float(f.z * a), float(f.z), 0, 0,
             float(b), 0},
            pack(p, 0),
            pack(r, tx),
            pack(u, ty),
            pack(f, seconds),
            pack(basis.local(sunlight(hour)), exposure),
            {float(w), float(h), float(mpp), float(nearZ)},
            {extent, float(1 / radius), float(resolution), float(debug)},
            {float(std::cos(lat)), float(std::sin(lat)), float(px), float(py)},
            {float(std::remainder(p.x, period)), float(std::remainder(p.z, period)),
             float(radius * std::cos(centerLat * rad)), 1.f},
            {float(std::floor(mx)), float(std::floor(my)), float(mx - std::floor(mx)),
             float(my - std::floor(my))},
            {float(basis.east.y), 0, float(-basis.east.x), 0},
            {float(std::remainder(origin.x, 8192.)), float(std::remainder(origin.y, 8192.)),
             float(std::remainder(origin.z, 8192.)), 0},
            bay,
            site,
            {},
            {},
            {},
            {},
            {},
            cam.eye};
}

void reproject(Frame& f, const Frame& prev, uint32_t number) {
    // A stratified eight-point pattern. X/Y are framebuffer pixels. The
    // previous matrix projects an unjittered ray into the resolved image.
    constexpr int pattern[8][2] = {{1, -3}, {-1, 3}, {5, 1}, {-3, -5}, {-5, 5}, {-7, -1}, {3, 7}, {7, -7}};
    uint32_t k = number % 8;
    float history = float(std::min(number, 9u)) / float(std::min(number, 9u) + 1);
    if (f.world.w != prev.world.w || f.viewport.x != prev.viewport.x || f.viewport.y != prev.viewport.y ||
        std::abs(f.forwardTime.w - prev.forwardTime.w) > .125f ||
        dot(xyz(f.forwardTime), xyz(prev.forwardTime)) < .98 || dot(xyz(f.sun), xyz(prev.sun)) < .98 ||
        length(f.camera - prev.camera) > std::max(500., double(f.eye.y) * .22))
        history = 0;
    f.sampleInfo = {pattern[k][0] / 16.f, pattern[k][1] / 16.f, history, float(k)};
    for (int col = 0; col < 16; col += 4) {
        f.viewProj[col] += 2 * f.sampleInfo.x / f.viewport.x * f.viewProj[col + 3];
        f.viewProj[col + 1] += 2 * f.sampleInfo.y / f.viewport.y * f.viewProj[col + 3];
    }
    if (history > 0) {
        auto current = tangent(geographic(f.camera)), last = tangent(geographic(prev.camera));
        auto row = [&](Float4 axis, double scale) {
            auto v = last.world(xyz(axis)) * scale;
            return pack(current.local(v), dot(f.camera - prev.camera, v));
        };
        f.lastX = row(prev.rightTan, 1. / prev.rightTan.w);
        f.lastY = row(prev.upTan, -1. / prev.upTan.w);
        f.lastZ = row(prev.forwardTime, 1.);
    }
}

std::vector<Patch> visiblePatches(const Frame& frame, bool cull) {
    std::vector<Patch> result;
    if (frame.eye.y >= 420000.)
        return result;
    result.reserve(maxPatches);
    const Vec3 f = xyz(frame.forwardTime), r = xyz(frame.rightTan), u = xyz(frame.upTan);
    const Vec3 x = f * frame.rightTan.w, y = f * frame.upTan.w;
    const std::array<Vec3, 5> planes = {x + r, x - r, y + u, y - u, f};
    const double reach = std::min(800000., 150000. + 1.5 * frame.eye.y);
    int first = 0;
    while (first + 1 < levels && finestStep * (1 << first) <= frame.viewport.z)
        ++first;
    for (int k = first; k < levels; ++k) {
        const double step = finestStep * (1 << k);
        const double x0 = std::floor(frame.grid.x / step) * step - frame.grid.x;
        const double z0 = std::floor(frame.grid.y / step) * step - frame.grid.y;
        for (int j = -4; j < 4; ++j)
            for (int i = -4; i < 4; ++i) {
                if (k != first && i >= -2 && i < 2 && j >= -2 && j < 2)
                    continue;
                if (cull) {
                    double dx = x0 + (i + .5) * patchSide * step, dz = z0 + (j + .5) * patchSide * step;
                    // Include the morph band and horizontal component of radial elevation.
                    double half = step * (patchSide * .5 + 1.5);
                    double nearX = std::max(0., std::abs(dx) - half),
                           nearZ = std::max(0., std::abs(dz) - half);
                    double near2 = nearX * nearX + nearZ * nearZ;
                    if (near2 > reach * reach)
                        continue;
                    double farX = std::abs(dx) + half, farZ = std::abs(dz) + half;
                    double far2 = farX * farX + farZ * farZ;
                    double low = -frame.eye.y - far2 / (radius + std::sqrt(radius * radius - far2));
                    double high = maxRelief - frame.eye.y - near2 / (2 * radius);
                    bool hidden = false;
                    for (Vec3 plane : planes) {
                        double support = plane.x * dx + plane.z * dz +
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
