#include "world.hpp"
#include "ephemeris.hpp"
#include "moon.hpp"
#include "world_flight.hpp"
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
    if (preset>=firstCityView) return worldFlight(preset,seconds).camera;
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
    return SolarTrack{}.direction(hour);
}
Frame frameOf(const Camera& cam, uint32_t w, uint32_t h, double seconds, double hour, float exposure,
              int debug, const SolarTrack* track) {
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
    const SolarTrack& orbit = track ? *track : SolarTrack{};
    const double rotation = (orbit.rightAscension - centerLon + (hour - 12.) * 15.) * rad;
    double inverse = 1. / orbit.distance;
    // On a level sheet the mirrored scene begins at the horizon. Allocate
    // its unused sky area to buildings and hills above the current view.
    // A guard angle at all four edges covers nearby wave perturbations.
    double horizon = f.y / (ty * std::max(1.e-5,u.y));
    double top = std::clamp(horizon-.10/ty,-1.-std::clamp(.095/ty,.06,.51),.68);
    double bottom = 1. + std::clamp(.34/ty,.17,2.35);
    double mirrorX = 1. / (1. + std::clamp(.123/tx,.055,.54));
    double mirrorY = 2. / (bottom-top);
    Frame result{{float(r.x / tx), float(-u.x / ty), float(f.x * a), float(f.x), float(r.y / tx), float(-u.y / ty),
             float(f.y * a), float(f.y), float(r.z / tx), float(-u.z / ty), float(f.z * a), float(f.z), 0, 0,
             float(b), 0},
            pack(p, 0),
            pack(r, tx),
            pack(u, ty),
            pack(f, seconds),
            pack(basis.local(orbit.direction(hour)), exposure),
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
            {},
            {},
            {},
            {},
            {},
            {},
            {},
            {},
            {},
            {},
            {float(inverse),float(inverse*inverse),0.f,1.f},
            {},
            {float(mirrorX),float(mirrorY),float(1.-mirrorY*bottom),float(top)},
            {float(orbit.dayOfYear), track ? 1.f : 0.f, float(orbit.declination), 0.f},
            {},{},{},{},{},
            cam.eye};
    // Match the original June solstice sun to the Moon and stars on
    // 21 June 2021 for undated shots. One scene keeps a rigid sky.
    placeSky(result, track ? orbit.epoch : 7842., rotation, basis);
    return result;
}

static int innerRing(const Frame& frame) {
    int first = 0;
    const float threshold = std::max(frame.viewport.z, frame.ocean.y);
    while (first + 1 < levels && finestStep * (1 << first) <= threshold)
        ++first;
    return first;
}

void surfaceResolution(Frame& frame, bool waves, double seconds, double ground) {
    // Only resolve metre and sub-metre relief at low altitude. The extra
    // near rings collapse exactly like the outer rings at their LOD limit.
    auto fade = [](float x) {
        x = std::clamp(x, 0.f, 1.f);
        return x * x * (3.f - 2.f * x);
    };
    auto& ocean = frame.ocean;
    ocean.x = waves ? fade((5600.f - frame.eye.y) / 2600.f) * fade((frame.globe.x-.12f)/.15f) : 0.f;
    ocean.y = std::clamp((frame.eye.y - float(ground) - 14.f) * .014f, 0.f, finestStep * 4);
    ocean.z = finestStep * (1 << innerRing(frame));
    ocean.w = float(std::remainder(seconds, 1024.));
}

namespace {
void jitterProjection(Frame& f) {
    for (int col = 0; col < 16; col += 4) {
        f.viewProj[col] += 2 * f.sampleInfo.x / f.viewport.x * f.viewProj[col + 3];
        f.viewProj[col + 1] += 2 * f.sampleInfo.y / f.viewport.y * f.viewProj[col + 3];
    }
}

// Index in the base-2 radical-inverse sequence, ranked over exactly count
// values. Partition by successive low bits, flipping alternating partitions.
// This keeps the centroid at the pixel centre even for odd sample counts.
uint32_t stratum(uint32_t i, uint32_t count) {
    uint32_t rank = 0;
    for (uint32_t mask = 0x55; count > 1; mask >>= 1) {
        uint32_t evens = (count + 1) / 2;
        bool odd = (i & 1) != 0;
        if (odd != bool(mask & 1))
            rank += odd ? evens : count - evens;
        count = odd ? count - evens : evens;
        i >>= 1;
    }
    return rank;
}
} // namespace

void reproject(Frame& f, const Frame& prev, uint32_t number) {
    f.cloudHistory = {};
    if (f.metering.z > 0) {
        // A frozen exposure has neither camera motion nor a preceding
        // cloud image. Each sample marches the whole volume independently.
        uint32_t count = uint32_t(f.metering.z);
        auto offset = [count](uint32_t i) { return (float(i) + .5f) / float(count) - .5f; };
        f.sampleInfo = {offset(number), offset(stratum(number, count)), float(number) / float(number + 1),
                        float(number)};
        jitterProjection(f);
        return;
    }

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
    f.metering.y = std::min(.125f, std::abs(f.forwardTime.w - prev.forwardTime.w));
    f.sampleInfo = {pattern[k][0] / 16.f, pattern[k][1] / 16.f, history, float(k)};
    jitterProjection(f);
    if (history > 0) {
        auto current = tangent(geographic(f.camera)), last = tangent(geographic(prev.camera));
        auto row = [&](Float4 axis, double scale) {
            auto v = last.world(xyz(axis)) * scale;
            return pack(current.local(v), dot(f.camera - prev.camera, v));
        };
        f.lastX = row(prev.rightTan, 1. / prev.rightTan.w);
        f.lastY = row(prev.upTan, -1. / prev.upTan.w);
        f.lastZ = row(prev.forwardTime, 1.);
        // A cloud in front of a mountain has a different parallax from the
        // terrain. Track the parcel at its own distance and undo advection.
        // A disabled pass also invalidates its image for the next draw.
        if (f.hasCloudDeck() && prev.hasCloudDeck()) {
            auto drift = [](const Frame& v) {
                return Vec3{v.wind.x * double(v.wind.w) + v.advection.x, 0.,
                            v.wind.y * double(v.wind.w) + v.advection.y};
            };
            Vec3 displacement = current.local(f.camera - prev.camera) + drift(prev) - drift(f);
            double difference = 4. * std::abs(f.weather.x - prev.weather.x) +
                                2. * std::abs(f.weather.w - prev.weather.w) +
                                4. * std::abs(f.scud.x - prev.scud.x) +
                                .004 * std::min(f.scud.x, prev.scud.x) * std::abs(f.scud.y - prev.scud.y) +
                                .005 * std::abs(f.weather.y - prev.weather.y) +
                                .001 * std::abs(f.weather.z - prev.weather.z) +
                                .015 * std::abs(f.wind.w - prev.wind.w) +
                                5. * std::abs(f.lightning.w - prev.lightning.w);
            // An interleaved sample can be three frames old. If the near
            // side of the bank moves several pixels in a single frame,
            // trace the whole bank and still pass its motion to the lens.
            float bottom = f.scud.x > .001f ? std::min(f.scud.y, f.weather.y) : f.weather.y;
            float gap = std::max(bottom - f.eye.y, f.eye.y - f.weather.y - f.weather.z);
            float range = std::max(750.f, gap + .16f * f.weather.z);
            float pixel = 2.f * f.upTan.w * range / f.viewport.y;
            float confidence = float(1. - smooth(.03, .84, difference));
            if (length(displacement) > std::max(6.f, 5.f * pixel))
                confidence = 0.f;
            f.cloudHistory = pack(displacement, confidence);
        }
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
    const int first = innerRing(frame);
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
                    double low = -14.0 - frame.eye.y - far2 / (radius + std::sqrt(radius * radius - far2));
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
