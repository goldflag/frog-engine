#include "pedestrians.hpp"
#include "shibuya.hpp"
#include "city_stream.hpp"
#include "central_park.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace frog {
namespace {
constexpr float pi = float(180 * rad), tau = 2 * pi;
float ramp(float a, float b, float v) {
    float u = std::clamp((v - a) / (b - a), 0.f, 1.f);
    return u * u * (3 - 2 * u);
}
uint32_t mixBits(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
float noise(uint32_t key) {
    return float(mixBits(key) >> 8) * (1.f / 16777216.f);
}

Point operator+(Point a, Point b) {
    return {a.x + b.x, a.z + b.z};
}
Point operator-(Point a, Point b) {
    return {a.x - b.x, a.z - b.z};
}
Point operator*(Point a, float s) {
    return {a.x * s, a.z * s};
}
Point right(Point a) {
    return {-a.z, a.x};
}
float dot(Point a, Point b) {
    return a.x * b.x + a.z * b.z;
}
float squared(Point a) {
    return dot(a, a);
}
float sq(float v) {
    return v * v;
}
Point turn(Point d, float angle) {
    return d * std::cos(angle) + right(d) * std::sin(angle);
}

// A route is confined to a single clear stretch of pavement. On a wide
// sidewalk the two directions are connected by round ends. On a narrow
// one a solitary walker turns in place and waits before retracing the path.
constexpr float passing = .628f;
struct Line {
    Point start, axis;
    float length, half;
    uint32_t seed;
    unsigned first = 0, count = 0;
    bool walkable, built = false;
};
struct LandmarkLot {
    Point center, east;
    float width, depth;
};

// High footfall at major shopping streets; the fallback responds to the
// number of surveyed buildings and the class of street in any other town.
float activity(Geo at, size_t buildings) {
    auto district = [&](double lat, double lon, float extent) {
        float east = float((at.lon - lon) * radius * rad * std::cos(lat * rad));
        float south = float((at.lat - lat) * radius * rad);
        return 1 - ramp(extent * .34f, extent, std::sqrt(sq(east) + sq(south)));
    };
    float urban = ramp(40, 1450, float(buildings));
    float busy = std::max({.51f * district(40.7581, -73.9855, 750), .26f * district(51.512, -.139, 880),
                           .16f * district(48.871, 2.331, 1120), .64f * district(35.6595, 139.7005, 620)});
    return .013f + urban * (.135f + busy);
}

struct Walkways {
    TileKey key{};
    // Each link names a street, footprint, or tree. Bound pathological
    // input at the page level. All spatial queries run only to build a
    // route, never to find or steer an individual on every frame.
    static constexpr int bins = 48;
    struct Link {
        int id, next;
    };
    std::array<int, bins * bins> heads;
    std::vector<Link> links;
    std::vector<Line> streets;
    Point junction{};
    std::vector<WalkRoute> routes;
    size_t platformCount{};
    std::vector<LandmarkLot> lots;
    float span{}, chartCurve{};
    bool full{};

    int bin(float p) const { return std::clamp(int((p / span + .5f) * bins), 0, bins - 1); }
    void insert(Point p, Point extents, int id) {
        int x0 = bin(p.x - extents.x), x1 = bin(p.x + extents.x);
        int z0 = bin(p.z - extents.z), z1 = bin(p.z + extents.z);
        if (links.size() + (x1 - x0 + 1) * (z1 - z0 + 1) > 131072) {
            full = true;
            return;
        }
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) {
                auto& head = heads[z * bins + x];
                links.push_back({id, head});
                head = int(links.size()) - 1;
            }
    }
    // Street endpoints are in packed Mercator pixels. Walk and test in
    // the same tangent plane as the actual footprint and tree vertices.
    Point local(uint32_t packed) const {
        float x = (float(packed & 65535) - 24576.f) * (span / 32768);
        float z = (float(packed >> 16) - 24576.f) * (span / 32768);
        return {x, z * (1 + z * chartCurve)};
    }

    void index(const VectorTile& tile) {
        key = tile.key;
        span = float(tile.span);
        chartCurve = float(.5 * std::tan(tile.origin.lat * rad) / radius);
        links.clear();
        streets.clear();
        if (tile.key == shibuya::key)
            junction = shibuya::origin(tile.origin);
        routes = centralParkRoutes(tile);
        platformCount = routes.size();
        lots.clear();
        heads.fill(-1);
        full = false;
        for (auto& s : tile.streets) {
            Point a = local(s.a), b = local(s.b), d = b - a;
            float length = std::sqrt(squared(d)), half = float(s.traits & 4095) * .005f;
            if (length < .05f)
                continue;
            // Use local and arterial street sidewalks and urban paths,
            // never place people on railway, service, or airfield strips.
            bool footway = s.groundWalk();
            bool walk = !(s.traits & 0xe000u) && (half > 3.7f || footway) && length > 5;
            float pad = half + 4.7f;
            insert((a + b) * .5f, {std::abs(d.x) * .5f + pad, std::abs(d.z) * .5f + pad},
                   int(streets.size()));
            streets.push_back(
                {a, d * (1 / length), length, half, mixBits(s.seed ^ s.a ^ (s.b * 43u)), 0, 0, walk});
        }
        for (unsigned i = 0; i < tile.buildings.size(); ++i) {
            auto& b = tile.buildings[i];
            if (b.base > 2.6f || b.count < 3)
                continue;
            auto a = b.axes;
            insert({b.center.x, b.center.z},
                   {std::abs(a.x) * a.z + std::abs(a.y) * a.w + 1.7f,
                    std::abs(a.y) * a.z + std::abs(a.x) * a.w + 1.7f},
                   -1 - int(i));
        }
        for (unsigned i = 0; i < tile.trees.size(); ++i)
            insert(tile.trees[i].center, {1.8f, 1.8f}, int(i + streets.size()));
        for (auto& s : cityLandmarks()) {
            Point p{float(std::remainder(s.at.lon - tile.origin.lon, 360.) * rad * radius *
                          std::cos(tile.origin.lat * rad)),
                    float((tile.origin.lat - s.at.lat) * rad * radius)};
            if (std::max(std::abs(p.x), std::abs(p.z)) > .51f * span + s.east + s.south + 2)
                continue;
            lots.push_back({p,
                            {float(std::cos(s.angle * rad)), float(std::sin(s.angle * rad))},
                            float(s.east + 1),
                            float(s.south + 1)});
        }
    }

    static bool wall(Point p, const Building& b, const VectorTile& tile) {
        Point delta = p - Point{b.center.x, b.center.z}, dir{b.axes.x, b.axes.y};
        constexpr float buffer = .85f;
        if (std::abs(dot(delta, dir)) > b.axes.z + buffer ||
            std::abs(dot(delta, right(dir))) > b.axes.w + buffer)
            return false;
        const Point* loop = tile.points.data() + b.first;
        bool inside = false;
        for (unsigned i = 0, j = b.count - 1; i < b.count; j = i++) {
            Point a = loop[j], d = loop[i] - a, v = p - a;
            float t = std::clamp(dot(d, v) / std::max(1.e-8f, squared(d)), 0.f, 1.f);
            if (squared(v - d * t) < sq(buffer))
                return true;
            if ((a.z > p.z) != (loop[i].z > p.z) && v.x < d.x * v.z / d.z)
                inside = !inside;
        }
        return inside;
    }

    bool clear(Point p, int id, const VectorTile& tile) const {
        // The shared scramble phase owns the crossing and both waiting
        // areas, including the unmarked plaza south of the junction.
        if (tile.key == shibuya::key && squared(p - junction) < sq(34.f))
            return false;
        Point uv{p.x / span + .5f, p.z * (1 - p.z * chartCurve) / span + .5f};
        float pad = 1.5f / span;
        if (std::min({uv.x, uv.z, 1 - uv.x, 1 - uv.z}) < pad)
            return false;
        int pixel = int(uv.z * 512) * 512 + int(uv.x * 512);
        if (tile.ground[4 * pixel + 1] >= 18)
            return false;
        for (auto& lot : lots) {
            auto d = p - lot.center;
            if (std::abs(dot(d, lot.east)) < lot.width && std::abs(dot(d, right(lot.east))) < lot.depth)
                return false;
        }
        for (int k = heads[bin(p.z) * bins + bin(p.x)]; k >= 0; k = links[k].next) {
            int j = links[k].id;
            if (j == id)
                continue;
            if (j < 0) {
                if (wall(p, tile.buildings[-1 - j], tile))
                    return false;
                continue;
            }
            if (j >= int(streets.size())) {
                if (squared(p - tile.trees[j - streets.size()].center) < sq(1.25f))
                    return false;
                continue;
            }
            auto& other = streets[j];
            auto& own = streets[id];
            auto d = p - other.start;
            float along = std::clamp(dot(d, other.axis), 0.f, other.length);
            // Reserve the shared corner for one of the approaches. This
            // order does not depend on tile arrival or camera direction.
            bool prior = other.half > own.half || (other.half == own.half && j < id);
            float gap = other.half < 1.35f ? (prior ? 2.12f : .0f)
                                           : other.half + (other.walkable && prior ? 4.28f : 1.45f);
            if (squared(d - other.axis * along) < sq(gap))
                return false;
        }
        return true;
    }

    void build(int id, const VectorTile& tile) {
        auto& line = streets[id];
        line.first = unsigned(routes.size());
        line.built = true;
        bool path = line.half < 1.35f;
        float offset = path ? 0.f : line.half + 2.25f;
        Point side = right(line.axis);
        for (float sign : {1.f, -1.f}) {
            if (path && sign < 0)
                break;
            Point base = line.start + side * (offset * sign);
            constexpr float step = .72f;
            int run = 0, start = 0;
            int n = std::min(int((line.length - 2) / step), 4500);
            for (int k = 0; k <= n; ++k) {
                Point p = base + line.axis * (1.f + k * step);
                int lanes = 0;
                if (k < n) {
                    if (clear(p - side * passing, id, tile))
                        lanes |= 1;
                    if (clear(p + side * passing, id, tile))
                        lanes |= 2;
                    if (lanes == 3 && !clear(p, id, tile))
                        lanes = 0;
                    // Narrow lots can leave less than two metres between
                    // kerb and facade. Retain a single file there.
                    if (!path && lanes == 0 && clear(p - side * sign, id, tile))
                        lanes = 4;
                }
                if (lanes == run)
                    continue;
                float length = (k - start - 2) * step;
                if (run && length > 1.5f) {
                    Point a = base + line.axis * (1 + (start + .5f) * step);
                    bool wide = run == 3;
                    if (!wide)
                        a = a + side * (run == 4 ? -sign : run == 1 ? -passing : passing);
                    uint32_t seed = mixBits(line.seed + 59 * start + (sign > 0 ? 1 : 2));
                    float density =
                        activity(tileLocation(tile, a + line.axis * (.5f * length)), tile.buildings.size());
                    density *= path ? (line.half < 1.2f ? .63f : .94f) : line.half < 4 ? .71f : 1.f;
                    float speed = .94f + .57f * noise(seed + 1);
                    float target = length * density * (.82f + .36f * noise(seed + 2));
                    unsigned total = unsigned(target + noise(seed + 3));
                    if (total) {
                        // Standers are separate from the path. Leave room
                        // beyond each turning circle, including rain cover.
                        auto wait = [&](unsigned j) {
                            float b = std::min(1.f, density * 2.1f);
                            return unsigned(noise(seed + j) < b) +
                                   unsigned(wide && noise(seed + j) < b * .53f);
                        };
                        unsigned atA = 0, atB = 0;
                        if (length > (wide ? 10.f : 7.5f)) {
                            atA = std::min(total - 1, wait(4));
                            atB = std::min(total - 1 - atA, wait(5));
                        }
                        unsigned walkers = total - atA - atB;
                        if (!wide) {
                            atA = unsigned(total >= 2 && length > 6);
                            atB = unsigned(total >= 3 && length > 8.5f);
                            walkers = 1;
                        }
                        if (length < 5) {
                            atA = std::min(total, wide ? 2u : 1u);
                            walkers = 0;
                        }
                        // Reserve an additional half metre on broad stretches
                        // so companions can walk abreast between passing places.
                        bool social = wide && line.half >= 1.2f && length > 17 && walkers > 3;
                        for (float t = 3; social && t < length - 3; t += step) {
                            auto center = a + line.axis * t;
                            social = clear(center - side * 1.096f, id, tile) &&
                                     clear(center + side * .864f, id, tile);
                        }
                        routes.push_back(
                            {a, line.axis, length, speed, seed, walkers, atA + 4 * atB, wide, social});
                    }
                }
                run = lanes;
                start = k;
            }
        }
        line.count = unsigned(routes.size()) - line.first;
    }
};

struct Walker {
    Point p, dir;
    uint32_t id;
    double travelled;
    float moving, glance;
    float strideScale = 1;
};

// All clocks are absolute. Periodic reduction in double keeps shoe
// placement and the turnarounds reproducible after scrubbing or a long run.
double cycle(double value, double period) {
    return value - period * std::floor(value / period);
}
template <class Emit> void travel(const WalkRoute& route, double time, float rain, Emit emit) {
    auto a = route.start, d = route.axis, b = a + d * route.length;
    uint32_t seed = route.seed;
    if (route.period) {
        constexpr float ease = .76f;
        for (unsigned i = 0; i < route.walkers; ++i) {
            auto id = mixBits(seed + 908 + i);
            double t = cycle(time - route.release - .31 - .64 * noise(id), 2. * route.period);
            bool reverse = t >= route.period;
            float u = float(t - (reverse ? route.period : 0));
            if (i == 1)
                reverse = !reverse;
            float travel = route.length / route.speed;
            float start = std::min(u, ease), stop = std::clamp(u - travel, 0.f, ease);
            float s = route.speed * (.5f * (sq(start) - sq(stop)) / ease + std::clamp(u - ease, 0.f, travel));
            float angle = pi * ramp(route.period - 4.7f, route.period - 3.f, u);
            Point q = a + d * (reverse ? route.length - s : s);
            if (route.walkers > 1)
                q = q + right(d) * (i ? .675f : -.675f);
            emit(Walker{q, turn(d * (reverse ? -1.f : 1.f), angle), id, s, (start - stop) / ease,
                        .3f * std::sin(angle)});
        }
        return;
    }
    auto group = [&](Point p, float end, int n) {
        for (int i = 0; i < n; ++i) {
            auto id = mixBits(seed + (end < 0 ? 10 : 12) + i);
            float side = (n == 2 ? (i ? passing : -passing) : 0);
            auto centre = p + right(d) * side - d * (.14f * end);
            float angle = n == 2 ? -end * side * 1.72f : 1.34f * (noise(id) - .5f);
            emit(Walker{centre, turn(d * end, angle), id, 0, 0, angle * .18f});
        }
    };
    unsigned first = route.waiting & 3, last = route.waiting >> 2;
    group(a, -1, first);
    group(b, 1, last);
    if (!route.walkers)
        return;
    a = a + d * (first ? 1.54f : 0);
    b = b - d * (last ? 1.54f : 0);
    float length = dot(b - a, d);
    if (!route.wide) {
        float seconds = length / route.speed;
        constexpr float wait = 4.9f, ease = .82f;
        float half = seconds + ease + wait;
        float phase = float(cycle(time + 2 * half * noise(seed + 7), 2 * half));
        bool reverse = phase >= half;
        float t = reverse ? phase - half : phase;
        float start = std::min(t, ease), end = std::clamp(t - seconds, 0.f, ease);
        float s = (.5f * (sq(start) - sq(end)) / ease + std::clamp(t - ease, 0.f, seconds)) * route.speed;
        float rotate = pi * ramp(half - 2.5f, half - .73f, t);
        emit(Walker{a + d * (reverse ? length - s : s), turn(d * (reverse ? -1.f : 1.f), rotate),
                    mixBits(seed + 19), s, (start - end) / ease, .29f * std::sin(rotate)});
        return;
    }
    // Stagger neighbours along the loop. A single group speed prevents
    // overtaking collisions, but phase, stride length and gait all differ.
    a = a + d * passing;
    b = b - d * passing;
    length -= 2 * passing;
    float half = length + pi * passing;
    unsigned count = std::min(route.walkers, unsigned(2 * half / 1.8f));
    if (!count)
        return;
    // Divide the free distance into variable gaps. Keep a minimum
    // headway even around the turns. This leaves pockets of space
    // between small groups instead of evenly spaced rows.
    constexpr float minimum = 1.56f;
    auto friends = [&](unsigned i) {
        return route.social && (i & ~1u) + 1 < count && noise(seed + 402 + i / 2) < .58f;
    };
    auto weight = [&](unsigned i) {
        if ((i & 1) == 0 && friends(i))
            return 0.f;
        float r = noise(seed + i * 83 + 46);
        return .032f + r * r * r;
    };
    float total = 0;
    for (unsigned i = 0; i < count; ++i)
        total += weight(i);
    float extra = (2 * half - count * minimum) / total;
    double distance = time * route.speed;
    float phase = float(cycle(distance + noise(seed + 6) * 2 * half, 2 * half));
    float dry = 1 - ramp(.0f, .36f, rain);
    float offset = 0;
    unsigned previousCut = 4;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t id = mixBits(seed + 19 + i);
        // Break up repeating silhouettes, particularly within a pair.
        if ((id & 3u) == previousCut)
            id ^= 1u + (id >> 8) % 3u;
        previousCut = id & 3u;
        float s = phase + offset;
        offset += minimum + extra * weight(i);
        if (s >= 2 * half)
            s -= 2 * half;
        bool reverse = s >= half;
        if (reverse)
            s -= half;
        Point f = d * (reverse ? -1.f : 1.f);
        float drift = (noise(id + 2) - .5f) * .082f;
        float wavePhase = tau * noise(id + 9);
        float bias = (.035f + (.18f * noise(id + 10) - .086f) * dry);
        if (reverse && route.social)
            bias = .148f;
        float sign = (i & 1) ? -1.f : 1.f;
        bool pair = !reverse && friends(i);
        auto path = [&](float along) {
            float straight = std::min(along, length - along);
            float wave = .09f * std::sin(.39f * along + wavePhase);
            float r = passing + drift + ramp(.0f, 3.f, straight) * (wave * (.46f + .29f * dry) + bias);
            if (reverse && route.social)
                r = std::lerp(r, .855f + .39f * (drift + wave), ramp(.0f, 2.1f, straight) * dry);
            if (pair) {
                // One of the flows has room to walk side by side. The pair
                // tapers back to single file near a corner or in heavy rain.
                float mid = along + sign * .5f * minimum;
                float arc = .5f * pi * dry * ramp(2.55f, 7.5f, std::min(mid, length - mid));
                along += sign * .684f * (1 - std::cos(arc));
                r = std::lerp(r, passing + sign * .47f, std::sin(arc));
            }
            return Point{along, r};
        };
        Point lane = path(s);
        Point p = (reverse ? b : a) + f * std::min(lane.x, length);
        if (s > length)
            f = turn(f, (s - length) / passing);
        p = p - right(f) * lane.z;
        float strideScale = 1;
        if (s > 0 && s < length) {
            // Follow the tangent as the pair separates. A walker looking
            // straight ahead while stepping sideways appears to skate.
            Point tangent = path(s + .025f) - path(s - .025f);
            float along = std::sqrt(squared(tangent));
            f = (f * tangent.x - right(f) * tangent.z) * (1.f / along);
            strideScale = along / tangent.x;
        }
        float glance = pair ? .46f * sign * dry * ramp(.02f, .563f, std::abs(lane.x - s)) : 0;
        emit(Walker{p, f, id, distance + (lane.x - s), 1, glance, strideScale});
    }
}

// Bind-pose dimensions in metres (also in pedestrian.glsl). Positive
// rotation swings a hanging limb forward, towards local -Z.
constexpr float ankle = .082f, thigh = .435f, shin = .419f;
struct Step {
    float y, z, c, s;
};
Step foot(float phase, float stride, float weight, float idle, float grade) {
    // The ground contact point moves backward at exactly body speed in
    // local space. Rock around the heel at contact, then pivot on the toe
    // before leaving the ground. The return path matches both derivatives.
    float swing = ramp(.60f, 1.f, phase);
    float angle = .19f * (1 - ramp(.0f, .112f, phase)) - .79f * ramp(.365f, .625f, phase) +
                  .98f * ramp(.625f, .949f, phase);
    angle *= weight;
    float dz = angle < 0 ? -.172f : .066f;
    float z = std::lerp(idle, (phase - .216f - swing) * stride, weight);
    float c = std::cos(angle), s = std::sin(angle);
    float push = .035f * ramp(.52f, .637f, phase) * (1 - ramp(.645f, .78f, phase));
    float y = ankle * c + dz * s + weight * (push + .069f * (4 * swing * (1 - swing)));
    z += ankle * s + dz * (1 - c);
    // Tilt the sole into the tangent and follow the height under its ankle.
    y -= grade * z;
    float tilt = angle + std::atan(grade);
    return {y, z, std::cos(tilt), std::sin(tilt)};
}
Float4 leg(Step p, float hip) {
    // Two-link IK with the knee in front of the ankle-to-hip line.
    float y = hip - p.y, z = -p.z;
    float d2 = sq(y) + sq(z);
    float t = .5f * (d2 + sq(thigh) - sq(shin)) / d2;
    float bend = std::sqrt(std::max(0.f, sq(thigh) / d2 - sq(t)));
    float ky = t * y - bend * z, kz = t * z + bend * y;
    return {ky / thigh, kz / thigh, (y - ky) / shin, (z - kz) / shin};
}
Float4 arm(float upper, float lower) {
    return {std::cos(upper), std::sin(upper), std::cos(lower), std::sin(lower)};
}
void pose(Pedestrian& person, const Walker& w, double clock, float grade, float rainfall, bool carrying,
          bool canopy, bool phone) {
    float size = person.root.w, moving = w.moving;
    float stride = 1.185f + .219f * noise(w.id + 20);
    float phase = float(cycle(w.travelled / (size * stride) + noise(w.id + 21), 1.));
    stride *= w.strideScale;
    float rock = std::sin(tau * phase) * moving;
    float swing = std::cos(tau * (phase - .026f)) * moving;
    float idle = float(cycle(.71 * clock + noise(w.id + 22) * tau, tau));
    float stagger = (noise(w.id + 23) - .5f) * .21f;
    auto left = foot(phase, stride, moving, stagger, grade);
    auto right = foot(phase < .5f ? phase + .5f : phase - .5f, stride, moving, -stagger, grade);
    float hip = .923f - .029f * swing * swing - .003f * (1 - moving);
    auto reach = [](Step p) { return p.y + std::sqrt(std::max(.01f, sq(thigh + shin - .0015f) - sq(p.z))); };
    hip = std::min({hip, reach(left), reach(right)});
    person.leftLeg = leg(left, hip);
    person.rightLeg = leg(right, hip);
    person.feet = {left.c, left.s, right.c, right.s};
    float asymmetry = noise(w.id + 61) - .5f;
    float twist = -.105f * swing + .038f * std::sin(idle) + .23f * asymmetry * (1 - moving);
    float shift = -.022f * rock + (1 - moving) * (.013f * std::sin(idle) + .044f * asymmetry);
    float glance = w.glance + (.11f + .24f * (1 - moving)) * std::sin(idle + 2.6f);
    float inclination = .033f + .089f * noise(w.id + 24) + .045f * std::cos(idle) + .06f * rainfall;
    if (phone) {
        glance = -.14f;
        inclination += .32f;
    }
    person.trunk = {hip, shift, twist, glance};
    float lean = .015f + moving * (.022f + .027f * noise(w.id + 25)) + .034f * rainfall;
    person.motion = {inclination, lean, rock, person.motion.w};
    float a = (.205f + .153f * noise(w.id + 26)) * swing;
    float elbow = .149f + .227f * noise(w.id + 27);
    float relax = .036f * std::sin(idle + 3) + .16f * asymmetry;
    person.leftArm =
        carrying ? arm(-.048f - .29f * a, .027f - .32f * a) : arm(-.109f - a + relax, elbow - 1.3f * a);
    person.rightArm = canopy  ? arm(-.083f + .033f * rock, 1.97f + .041f * std::sin(idle))
                      : phone ? arm(.12f, 2.15f + .058f * std::sin(idle))
                              : arm(-.105f + a - relax, elbow + 1.28f * a - .18f * asymmetry);
}

// Muted neutrals dominate. A separate lining, footwear, bag and canopy
// palette keep two people wearing the same coat recognisably different.
constexpr uint32_t coats[] = {0x242831, 0x2b2c32, 0x202732, 0x29292d, 0x273749, 0x21252a, 0x313742, 0x444343,
                              0x4d555b, 0x534744, 0x3c483e, 0x382f34, 0x404962, 0x4b5361, 0x6a6158, 0x696c72,
                              0xaf9878, 0xc3b7a4, 0xdad9d4, 0x8e796c, 0x3c6484, 0x23587a, 0x265e61, 0x465f50,
                              0x844145, 0x782939, 0xb83334, 0xc98c36, 0xb96949, 0x9b8195, 0x807694, 0x7d93ab};
constexpr uint32_t pants[] = {0x1d2027, 0x262933, 0x2c2d30, 0x373c42, 0x283248, 0x343d54,
                              0x39516a, 0x485f78, 0x536883, 0x607088, 0x514744, 0x9d927f};
constexpr uint32_t skin[] = {0x704638, 0x8b5840, 0xaa674d, 0xb97a58, 0xc78a6b, 0xc58c6a, 0xd59a76,
                             0xe0a782, 0xe7b193, 0xdb9e81, 0xe2ac93, 0xe7b49b, 0xeebfa4, 0xe2b196};
constexpr uint32_t hair[] = {0x231d1d, 0x372821, 0x211e1e, 0x292021, 0x40302e, 0x694b39, 0x77503c,
                             0x6a4732, 0x91633e, 0x523326, 0xb18b5e, 0xc8a66f, 0x928376, 0xd1c4b1};
constexpr uint32_t shirts[] = {0xe3ded4, 0xe2e9ee, 0xc8cdd1, 0x9eb4ce,
                               0x232533, 0x4a5761, 0xb1a18e, 0x8c4640};
constexpr uint32_t shoes[] = {0x211e20, 0x27252a, 0x312b2a, 0x47352d, 0x603925, 0x2a3243, 0x787676, 0xcecbc2};
constexpr uint32_t bags[] = {0x28282b, 0x242a33, 0x382f2f, 0x5a4032, 0x804e31, 0x344459, 0x2c516f, 0xc6b494};
constexpr uint32_t covers[] = {0x1b2230, 0x252532, 0x212328, 0x29272d, 0x2b3344, 0x264668,
                               0x193346, 0x434851, 0x6a6871, 0x8e3848, 0xad322d, 0x40596f,
                               0x8294af, 0xa6747f, 0xd9d4cb, 0xc1b8ae};
template <size_t N> uint32_t pick(const uint32_t (&colors)[N], uint32_t key) {
    return colors[mixBits(key) % N];
}
unsigned dress(Pedestrian& p, const Walker& w, float rain, bool tokyo) {
    uint32_t id = w.id;
    unsigned cut = id % 4;
    bool canopy = noise(id + 30) < ramp(.025f, .66f, rain) * (tokyo ? .90f : .75f);
    bool pale = canopy && noise(id + 31) < (tokyo ? .52f : .065f);
    bool bag = noise(id + 32) < (cut == 0 ? .56f : .66f);
    bool phone = !canopy && noise(id + 33) < (.08f + .38f * (1 - w.moving));
    bool slim = cut == 1 || cut == 3;
    float stature = (slim ? .902f : .946f) + .13f * noise(id + 34);
    float width = (slim ? .91f : 1.f) + .24f * (noise(id + 35) - .38f);
    float depth = .96f + .71f * (width - .95f) + .128f * (noise(id + 36) - .5f);
    p.root.w = stature;
    p.body = {-w.dir.z, w.dir.x, width, depth};
    uint32_t coat = (cut == 2 || noise(id + 37) < .38f) ? coats[mixBits(id + 38) % 16] : pick(coats, id + 38);
    uint32_t trousers = cut == 2 ? pants[mixBits(id + 39) % 5] : pick(pants, id + 39);
    uint32_t flags = uint32_t(bag) | (uint32_t(phone) << 1) | (uint32_t(pale) << 2) |
                     (uint32_t(noise(id + 40) < .18f) << 3) | (uint32_t(canopy) << 4) |
                     (uint32_t(noise(id + 41) < .23f) << 5) | (cut << 6);
    p.fabric = {coat | (flags << 24), trousers | (mixBits(id + 42) & 0xff000000u), pick(shirts, id + 43),
                pick(shoes, id + 44)};
    p.detail = {pick(skin, id + 45), pick(hair, id + 46), pick(bags, id + 47),
                pale ? 0xb2b7bd : pick(covers, id + 48)};
    return 3 * (cut + (canopy ? 4 : 0));
}

constexpr float range = 147;
struct Pending {
    Walker walker;
    float distance;
    unsigned slot;
    bool platform{};
};
bool visible(const Frame& f, Point delta, float agl) {
    auto project = [&](Float4 v) { return delta.x * v.x + delta.z * v.z + (1 - agl) * v.y; };
    float forward = project(f.forwardTime);
    // Include sites just outside the image for shadow casters.
    return forward >= -7 && std::abs(project(f.rightTan)) <= forward * f.rightTan.w + 8 &&
           std::abs(project(f.upTan)) <= forward * f.upTan.w + 10;
}
} // namespace

struct Pedestrians::Cache {
    std::array<Walkways, citySlots> pages;
    std::vector<Pending> visible;
    std::array<Pedestrian, maxPedestrians> poses;
    std::array<unsigned, maxPedestrians> models;
    void queue(const WalkRoute& route, const Frame& f, float rain, float agl, unsigned slot, Point offset,
               float scale, bool platform = false) {
        travel(route, f.forwardTime.w, rain, [&](Walker w) {
            Point delta = offset + Point{scale * w.p.x, w.p.z};
            float r2 = squared(delta) + sq(agl - .9f);
            if (r2 >= sq(range) || r2 < .8f || !frog::visible(f, delta, agl))
                return;
            visible.push_back({w, std::sqrt(r2), slot, platform});
        });
    }
    void finish(std::span<const CityEntry>, const CityMap*, const Frame&, Terrain, float rain,
                std::vector<Pedestrian>&, PedestrianCounts&);
};
Pedestrians::Pedestrians() = default;
Pedestrians::~Pedestrians() = default;

void Pedestrians::sample(const CityStream& stream, const CityMap& map, const Frame& f, Terrain terrain,
                         std::vector<Pedestrian>& out, PedestrianCounts& counts) {
    sample(stream.entries(), map, f, terrain, out, counts);
}
void Pedestrians::sample(std::span<const CityEntry> entries, const CityMap& map, const Frame& f,
                         Terrain terrain, std::vector<Pedestrian>& out, PedestrianCounts& counts) {
    counts.fill(0);
    out.clear();
    if (f.site.w != 4.f || !std::isfinite(f.forwardTime.w) || f.eye.y > 8500)
        return;
    Geo eye = geographic(f.camera);
    float agl = float(eye.alt - terrain.surface(eye));
    if (!(agl > -12 && agl < range))
        return;
    if (!cache)
        cache = std::make_unique<Cache>();
    float rain = std::clamp(f.stream.w * (f.wind.z + .5f * f.advection.z), 0.f, 1.f);
    cache->visible.clear();
    for (unsigned i = 0; i < std::min<size_t>(citySlots, entries.size()); ++i) {
        auto m = map.transform[i];
        auto& entry = entries[i];
        if (m.w <= .01f || !entry.tile || entry.tile->streets.empty())
            continue;
        auto& tile = *entry.tile;
        Point offset{m.x - f.site.x, m.y - f.site.y};
        if (std::max(std::abs(offset.x), std::abs(offset.z)) > float(tile.span) * .51f + range ||
            tile.ground.size() < 4 * vectorGroundSide * vectorGroundSide || tile.span < 1)
            continue;
        auto& page = cache->pages[i];
        if (page.key != tile.key)
            page.index(tile);
        if (page.full)
            continue;
        Point at{-offset.x / m.z, -offset.z};
        if (tile.key == shibuya::key && squared(at - page.junction) < sq(range + 35)) {
            auto group = shibuya::crossing(f.forwardTime.w);
            for (size_t j = 0; j < group.count; ++j) {
                auto& person = group.people[j];
                auto p = page.junction + person.position;
                Point delta = offset + Point{m.z * p.x, p.z};
                float r2 = squared(delta) + sq(agl - .9f);
                if (r2 >= sq(range) || r2 < .8f || !visible(f, delta, agl))
                    continue;
                Walker w{p, person.heading, mixBits(0x761ac45u + person.id), person.travelled,
                         person.moving, 0};
                cache->visible.push_back({w, std::sqrt(r2), i});
            }
        }
        if (terrain.objects) {
            for (size_t j = 0; j < page.platformCount; ++j) {
                auto& route = page.routes[j];
                if (squared(at - route.start) < sq(range + route.length))
                    cache->queue(route, f, rain, agl, i, offset, m.z, true);
            }
        }
        for (unsigned j = 0; j < page.streets.size(); ++j) {
            auto& line = page.streets[j];
            if (!line.walkable)
                continue;
            auto d = at - line.start;
            float t = std::clamp(dot(d, line.axis), 0.f, line.length);
            if (squared(d - line.axis * t) + sq(agl) > sq(range + 12))
                continue;
            if (!line.built)
                page.build(int(j), tile);
            for (unsigned k = 0; k < line.count; ++k) {
                auto& route = page.routes[line.first + k];
                auto center = route.start + route.axis * (.5f * route.length);
                if (squared(at - center) > sq(range + 2 + .5f * route.length))
                    continue;
                cache->queue(route, f, rain, agl, i, offset, m.z);
            }
        }
    }
    cache->finish(entries, &map, f, terrain, rain, out, counts);
}

void Pedestrians::sampleBay(std::span<const WalkRoute> routes, const Frame& f, Terrain terrain,
                            std::vector<Pedestrian>& out, PedestrianCounts& counts) {
    counts.fill(0);
    out.clear();
    if (f.site.w != 1.f || !std::isfinite(f.forwardTime.w) || routes.empty() || terrain.bay.empty())
        return;
    float agl = float(f.eye.y - terrain.surface(fromBayChart({f.site.x, 0, f.site.y})));
    if (!(agl > -12 && agl < range))
        return;
    if (!cache)
        cache = std::make_unique<Cache>();
    float rain = std::clamp(f.stream.w * (f.wind.z + .5f * f.advection.z), 0.f, 1.f);
    cache->visible.clear();
    for (const auto& route : routes)
        cache->queue(route, f, rain, agl, 0, {-f.site.x, -f.site.y}, 1.f);
    cache->finish({}, nullptr, f, terrain, rain, out, counts);
}

void Pedestrians::Cache::finish(std::span<const CityEntry> entries, const CityMap* map, const Frame& f,
                                Terrain terrain, float rain, std::vector<Pedestrian>& out,
                                PedestrianCounts& counts) {
    auto& jobs = visible;
    auto order = [](const Pending& a, const Pending& b) {
        return a.distance < b.distance || (a.distance == b.distance && a.walker.id < b.walker.id);
    };
    size_t used = std::min(jobs.size(), size_t(maxPedestrians));
    if (used != jobs.size())
        std::nth_element(jobs.begin(), jobs.begin() + used, jobs.end(), order);
    std::sort(jobs.begin(), jobs.begin() + used, order);
    float edge = used < jobs.size() ? jobs[used].distance : range;
    float lens = std::clamp(f.viewport.y / (1800.f * f.upTan.w), .8f, 1.65f);
    for (size_t j = 0; j < used; ++j) {
        auto [w, dist, slot, platform] = jobs[j];
        const auto* tile = map ? &*entries[slot].tile : nullptr;
        auto m = map ? map->transform[slot] : Float4{0, 0, 1, 1};
        auto& p = poses[j];
        auto height = [&](Point v) {
            Geo at = tile ? tileLocation(*tile, v) : fromBayChart({v.x, 0, v.z});
            return float(terrain.surface(at, platform ? 0.f : dist));
        };
        float y = height(w.p);
        p.root = {m.x + m.z * w.p.x, y, m.y + w.p.z, 1};
        float grade = 0, crossfall = 0;
        if (dist < 38) {
            grade = std::clamp((height(w.p + w.dir * .42f) - y) / .42f, -.34f, .34f);
            crossfall = std::clamp((height(w.p + right(w.dir) * .42f) - y) / .42f, -.34f, .34f);
        }
        p.motion.w = m.w * ramp(.91f, 1.79f, dist) * (1 - ramp(edge * .71f, edge, dist));
        bool tokyo =
            tile && std::abs(tile->origin.lat - 35.67) < .16 && std::abs(tile->origin.lon - 139.74) < .23;
        unsigned style = dress(p, w, rain, tokyo);
        auto flags = p.fabric[0] >> 24;
        auto packGrade = [](float slope) { return uint32_t(128.5f + 350 * slope) << 24; };
        p.fabric[2] |= packGrade(grade);
        p.fabric[3] |= packGrade(crossfall);
        pose(p, w, f.forwardTime.w, grade, rain, (flags & 1) && (style / 3 % 4 >= 2), flags & 16, flags & 2);
        unsigned lod = dist < 17 * lens && j < 19 ? 0 : dist < 46 * lens && j < 78 ? 1 : 2;
        models[j] = style + lod;
        ++counts[style + lod];
    }
    PedestrianCounts starts{};
    for (size_t i = 1; i < counts.size(); ++i)
        starts[i] = starts[i - 1] + counts[i - 1];
    out.resize(used);
    for (size_t j = 0; j < used; ++j)
        out[starts[models[j]]++] = poses[j];
}

namespace {
// Reuse the indexed landmark buffers. The last two integers select a
// palette entry, optional accessory, joint and surface for pedestrian.vert.
enum Joint : uint32_t {
    Chest,
    Head,
    Hip,
    LeftLeg,
    RightLeg,
    LeftFoot,
    RightFoot,
    LeftArm,
    RightArm,
    LeftGrip,
    RightGrip,
    Shade
};
enum Ink : uint32_t { Outer, Trousers, Lining, Shoe, Skin, Hair, Bag, Canopy, Dark, Silver, White };
enum Finish : uint32_t { Cloth, Face, Flesh, Locks, Leather, Metal, Nylon, Suits, Denim, Screen, Rib };
enum Variant : uint32_t { Always, Carry, Mobile, Empty, Hat, Bare };
struct Paint {
    Ink ink;
    Finish finish = Cloth;
    Variant when = Always;
    float tone = 1;
};
struct Band {
    double y, half, front, back;
    int last = 2; // disappear after this LOD
    double light = 1, dx = 0;
};
struct Artist {
    Landmark mesh;
    unsigned cut;
    int lod;
    bool wet;
    int segments(int near, int middle, int far) const { return lod == 0 ? near : lod == 1 ? middle : far; }
    bool slim() const { return cut == 1 || cut == 3; }
    bool close() const { return lod == 0; }
    uint32_t next() const { return uint32_t(mesh.vertices.size()); }
    void vertex(Vec3 p, Vec3 n, Joint bone, Paint dye, double light = 1, double striation = 0) {
        mesh.vertices.push_back({float(p.x), float(p.y), float(p.z), float(n.x), float(n.y), float(n.z),
                                 float(light * dye.tone), float(striation), dye.ink | (dye.when << 8),
                                 bone | (dye.finish << 8)});
    }
    void tri(uint32_t a, uint32_t b, uint32_t c) { mesh.indices.insert(mesh.indices.end(), {a, b, c}); }
    void quad(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
        tri(a, b, c);
        tri(a, c, d);
    }
    void panel(Joint bone, Paint dye, Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
        Vec3 normal = unit(architecture::cross(b - a, d - a));
        uint32_t start = next();
        for (auto p : {a, b, c, d})
            vertex(p, normal, bone, dye);
        quad(start, start + 1, start + 2, start + 3);
    }
    void stroke(Joint bone, Paint dye, Vec3 a, Vec3 b, double width, int n = 5) {
        Vec3 d = unit(b - a);
        auto u = unit(architecture::cross(d, std::abs(d.y) < .97 ? Vec3{0, 1, 0} : Vec3{0, 0, 1}));
        auto v = architecture::cross(d, u);
        auto start = next();
        for (int i = 0; i < n; ++i) {
            double angle = 2 * architecture::pi * i / n;
            Vec3 normal = u * std::cos(angle) + v * std::sin(angle);
            vertex(a + normal * width, normal, bone, dye);
            vertex(b + normal * width, normal, bone, dye);
            auto j = start + 2 * i, k = start + 2 * ((i + 1) % n);
            quad(j, k, k + 1, j + 1);
        }
    }

    // Non-circular cross-sections, curved profiles and local recesses.
    // Recompute the smooth normal from neighbouring rings *after* shaping.
    enum Form { Round, Crown, Skull, ShoeLast, Folds, Squared, Hood };
    void loft(Joint bone, Paint dye, double x, int n, std::initializer_list<Band> rows, Form form = Round,
              bool cap = false) {
        std::array<Band, 24> rings;
        int count = 0;
        for (auto r : rows)
            if (lod <= r.last)
                rings[count++] = r;
        std::array<Vec3, 24 * 24> points;
        for (int k = 0; k < count; ++k) {
            const auto& r = rings[k];
            for (int i = 0; i < n; ++i) {
                double a = 2 * architecture::pi * i / n;
                double s = std::sin(a), c = std::cos(a);
                double u = s, v = c;
                if (form == Squared || form == ShoeLast) {
                    auto rounded = [](double v) { return std::copysign(std::pow(std::abs(v), .58), v); };
                    u = rounded(s);
                    v = rounded(c);
                }
                if (form == ShoeLast)
                    u *= .92 + .14 * std::max(0., v);
                double y = r.y, w = r.half;
                double mid = .5 * (r.front + r.back), depth = .5 * (r.back - r.front);
                if (form == Skull && c > 0) {
                    // Cheekbone shelf, orbital recess, brow and chin.
                    double cheek = std::exp(-sq(float((y - 1.606) / .034)));
                    double eye = std::exp(-sq(float((y - 1.624) / .011)));
                    mid += (.005 * eye - .0035 * cheek) * c * std::abs(s) * 2;
                    v = std::pow(c, .78);
                }
                if (form == Crown) {
                    // The hairline drops behind the ears. Vary the fringe
                    // at the temples, parting and nape, not the forehead.
                    double fall = std::clamp((1.725 - y) / .081, 0., 1.);
                    double fringe = cut == 2 ? .032 : cut == 1 ? .009 : .017;
                    y += fall * (-.105 * (1 - smooth(-.85, .58, c)) + fringe * c + .012 * s +
                                 .008 * std::sin(3 * a + cut));
                    w *= 1 + .029 * fall * std::sin(5 * a + 4 * y + cut);
                    mid -= fall * (.005 * s + .003 * std::sin(3 * a));
                }
                if (form == Folds) {
                    double fold = .0028 * std::sin(5 * a + y * 16) + .0018 * std::sin(7 * a - y * 41);
                    depth += fold;
                    w += fold;
                }
                if (form == Hood)
                    y -= .039 * c;
                points[k * n + i] = {x + r.dx + u * w, y, mid - v * depth};
            }
        }
        uint32_t base = next();
        for (int k = 0; k < count; ++k)
            for (int i = 0; i < n; ++i) {
                int j = n * k + i;
                auto horizontal = points[k * n + (i + 1) % n] - points[k * n + (i + n - 1) % n];
                auto vertical = points[j + (k + 1 < count ? n : 0)] - points[j - (k ? n : 0)];
                vertex(points[j], unit(architecture::cross(vertical, horizontal)), bone, dye, rings[k].light);
                if (k + 1 < count) {
                    uint32_t a = base + j, b = base + k * n + (i + 1) % n;
                    quad(a, a + n, b + n, b);
                }
            }
        if (cap)
            for (int k : {0, count - 1}) {
                auto first = next();
                for (int i = 0; i < n; ++i) {
                    int index = (k ? n - 1 - i : i);
                    vertex(points[k * n + index], {0, k ? 1. : -1., 0}, bone, dye, k ? 1. : .48);
                    if (i >= 2)
                        tri(first, first + i - 1, first + i);
                }
            }
    }
    void oval(Joint bone, Paint dye, Vec3 p, Vec3 r, int n = 8) {
        loft(bone, dye, p.x, n,
             {{p.y - r.y, r.x * .19, p.z - .19 * r.z, p.z + .19 * r.z},
              {p.y - r.y * .58, r.x * .82, p.z - .82 * r.z, p.z + .82 * r.z, 0},
              {p.y, r.x, p.z - r.z, p.z + r.z},
              {p.y + r.y * .6, r.x * .81, p.z - .81 * r.z, p.z + .81 * r.z, 0},
              {p.y + r.y, r.x * .19, p.z - .19 * r.z, p.z + .19 * r.z}},
             Round, true);
    }

    void head() {
        loft(Chest, {Skin, Flesh}, 0, segments(10, 7, 4),
             {{1.396, .073, -.067, .082, 2, .51},
              {1.489, .058, -.071, .053, 1, .81},
              {1.552, .062, -.074, .048, 2, .73}});
        loft(Head, {Skin, Face}, 0, segments(20, 10, 6),
             {{1.504, .022, -.107, -.061, 2, .53},
              {1.516, .04, -.117, -.028, 0, .85},
              {1.535, slim() ? .051 : .058, -.114, .014, 1, .96},
              {1.551, slim() ? .059 : .065, -.119, .043, 0},
              {1.583, .074, -.113, .079, 2},
              {1.603, .077, -.113, .084, 0},
              {1.621, .077, -.108, .088, 0, .88},
              {1.638, .079, -.116, .088, 1},
              {1.675, .077, -.108, .079, 2, .88},
              {1.709, .054, -.079, .054, 1, .82},
              {1.724, .024, -.043, .021, 2}},
             Skull, true);
        if (close()) {
            for (double side : {-1., 1.})
                oval(Head, {Skin, Flesh, Always, .92f}, {side * .077, 1.589, -.007}, {.013, .031, .021});
            loft(Head, {Skin, Flesh}, 0, 8,
                 {{1.571, .009, -.121, -.097, 2, .68},
                  {1.578, .017, -.132, -.099, 2, .86},
                  {1.586, .012, -.137, -.107},
                  {1.603, .009, -.126, -.103},
                  {1.633, .008, -.112, -.102}});
        }
        int quality = segments(20, 10, 6);
        double lift = cut == 0 ? .011 : 0;
        loft(Head, {Hair, Locks}, 0, quality,
             {{1.641, .084, -.115, .094, 2, .72},
              {1.66, .091, -.122, .098, 1, .86},
              {1.689, .090, -.117, .092, 2},
              {1.716 + lift, .072, -.088, .073, 1, 1, .007},
              {1.735 + lift, .043, -.053, .038, 0, 1, .009},
              {1.742 + lift, .016, -.019, .017, 2, 1, .009}},
             Crown, true);
        if (close()) {
            // A swept section over the parting breaks the circular outline.
            double lift = cut == 2 ? .014 : .0;
            loft(Head, {Hair, Locks, Always, .94f}, .0, 9,
                 {{1.64 + lift, .006, -.107, -.081, 0, .8, -.056},
                  {1.667 + lift, .028, -.127, -.062, 0, .9, -.041},
                  {1.692 + lift, .052, -.121, -.06, 0, 1, -.014},
                  {1.711 + lift, .038, -.091, -.029, 0, 1, .012},
                  {1.726 + lift * .24, .013, -.066, -.028, 0, 1, .029}},
                 Round, true);
        }
        if (cut == 1) {
            // Curled-under bob, with two longer locks framing the cheek.
            loft(Head, {Hair, Locks}, 0, segments(12, 8, 5),
                 {{1.454, .077, .015, .097, 2, .74},
                  {1.472, .103, -.003, .113, 1, .87},
                  {1.541, .099, -.003, .113, 2},
                  {1.635, .091, -.018, .099, 2},
                  {1.696, .071, -.046, .08, 1}},
                 Folds, true);
            if (lod < 2)
                for (double side : {-1., 1.})
                    loft(Head, {Hair, Locks}, side * .077, segments(8, 5, 4),
                         {{1.475, .012, -.047, .016, 2, .67, side * .016},
                          {1.555, .023, -.075, .043, 2, 1, side * .006},
                          {1.633, .019, -.076, .043, 2},
                          {1.696, .011, -.064, .017, 1, 1, -side * .012}});
        }
        if (cut == 3)
            oval(Head, {Hair, Locks}, {0, 1.696, .086}, {.061, .057, .049}, segments(12, 7, 5));
        if (!wet && (cut == 0 || cut == 3)) {
            loft(Head, {Lining, Rib, Hat}, 0, segments(16, 9, 6),
                 {{1.629, .093, -.124, .106, 2, .78},
                  {1.657, .101, -.129, .112, 1},
                  {1.696, .098, -.124, .11, 2},
                  {1.745, .073, -.081, .086, 1},
                  {1.771, .022, -.023, .032, 2}},
                 Round, true);
        }
    }

    void lower() {
        loft(Hip, {Trousers, Denim}, 0, segments(14, 8, 6),
             {{.814, .104, -.076, .088, 2, .64},
              {.848, .165, -.091, .118, 1, .75},
              {.901, .183, -.11, .131, 2, .84},
              {1.048, .155, -.093, .098, 2, .63}},
             Round, true);
        for (double side : {-1., 1.}) {
            Joint leg = side < 0 ? LeftLeg : RightLeg, foot = side < 0 ? LeftFoot : RightFoot;
            double x = side * .094;
            double cuff = cut == 1 ? .047 : .058;
            // Taper through the knee then flare very slightly over the
            // shoe. The folded cuff hides the ankle even at full toe-off.
            loft(leg, {Trousers, Denim}, x, segments(12, 7, 4),
                 {{.086, cuff, -.064, .060, 2, .64},
                  {.108, cuff + .003, -.061, .057, 0, .94},
                  {.123, cuff - .002, -.059, .055, 0, .74},
                  {.139, cuff + .002, -.063, .057, 0},
                  {.206, cuff - .003, -.049, .051, 1},
                  {.337, cuff + .009, -.052, .076, 2},
                  {.421, cuff + .004, -.056, .073, 0},
                  {.463, cuff + .003, -.068, .051, 1, .86},
                  {.489, cuff + .011, -.075, .058, 0},
                  {.516, cuff + .005, -.072, .057, 2},
                  {.547, cuff + .013, -.069, .067, 0},
                  {.576, cuff + .011, -.074, .069, 1},
                  {.691, .079, -.1, .084, 1},
                  {.816, .089, -.106, .103, 2, .83},
                  {.904, .093, -.097, .125, 1, .72},
                  {.974, .079, -.089, .096, 2, .7}},
                 Folds, close());
            if (lod < 2) {
                loft(foot, {cut == 2 ? Dark : White, Leather, Always, cut == 2 ? .78f : .72f}, x,
                     segments(12, 7, 5),
                     {{.001, .048, -.167, .064, 2, .38},
                      {.009, .053, -.181, .069, 0, .75},
                      {.027, .053, -.183, .066, 2}},
                     ShoeLast, true);
                if (close())
                    for (int j = 0; j < 3; ++j) {
                        double h = .074 + j * .010;
                        double z = -.119 + .016 * j;
                        stroke(foot, {Shoe, Cloth, Always, 1.35f}, {x - .031, h, z},
                               {x + .031, h + .002, z + .006}, .0036, 4);
                    }
            }
            loft(foot, {Shoe, Leather}, x, segments(12, 7, 5),
                 {{lod == 2 ? .002 : .024, .052, -.18, .066, 2, .62},
                  {.052, .051, -.17, .063, 1},
                  {.073, .048, -.121, .063, 2},
                  {.097, .047, -.078, .061, 0},
                  {.127, .043, -.049, .054, 2, .74}},
                 ShoeLast, true);
        }
    }

    void sleeves() {
        for (double side : {-1., 1.}) {
            Joint arm = side < 0 ? LeftArm : RightArm;
            double x = side * .227;
            double sleeve = (slim() ? .053 : .059) + (cut == 0 ? .007 : 0.);
            loft(arm, {Outer, cut == 2 ? Suits : Cloth}, x, segments(10, 7, 5),
                 {{.831, .045, -.046, .047, 2, .73, side * .036},
                  {.854, .047, -.047, .049, 0, .91, side * .035},
                  {.872, .046, -.045, .047, 1, .73, side * .034},
                  {.889, .052, -.052, .051, 0, 1, side * .033},
                  {.916, sleeve - .006, -.052, .056, 0, .88, side * .032},
                  {1.009, sleeve, -.058, .064, 1, 1, side * .025},
                  {1.078, sleeve + .005, -.055, .078, 0, 1, side * .022},
                  {1.106, sleeve, -.052, .067, 2, .88, side * .02},
                  {1.131, sleeve + .003, -.065, .067, 0, 1, side * .018},
                  {1.226, sleeve + .007, -.065, .078, 1, 1, side * .011},
                  {1.326, sleeve + .014, -.078, .086, 2, 1, -side * .009},
                  {1.383, sleeve + .013, -.082, .078, 1, 1, -side * .021},
                  {1.425, .059, -.073, .066, 2, 1, -side * .049},
                  {1.444, .037, -.042, .048, 0, 1, -side * .072}},
                 Folds, true);
            if (lod == 2) {
                loft(arm, {Skin, Flesh}, x, 4,
                     {{.73, .024, -.023, .031, 2, .72, side * .035},
                      {.849, .029, -.036, .035, 2, .84, side * .035}});
                continue;
            }
            if (side < 0 || !wet) {
                Variant when = side > 0 ? Empty : Always;
                loft(arm, {Skin, Flesh, when}, x, segments(8, 5, 4),
                     {{.706, .007, -.023, .018, 2, .8, side * .009},
                      {.715, .013, -.035, .028, 0, .85, side * .021},
                      {.744, .018, -.042, .037, 0, .95, side * .033},
                      {.772, .021, -.039, .042, 0, 1, side * .037},
                      {.793, .022, -.04, .04, 2, 1, side * .039},
                      {.854, .026, -.032, .03, 2, .79, side * .037}},
                     Round, true);
                if (close()) {
                    oval(arm, {Skin, Flesh, when}, {side * .248, .781, -.035}, {.013, .032, .014}, 6);
                    for (int i = 0; i < 3; ++i) {
                        double z = .018 * (i - 1);
                        stroke(arm, {Skin, Flesh, when, .65f}, {side * .252, .712 + .005 * i, z},
                               {side * .28, .75 + .003 * i, z - .003}, .0016, 3);
                    }
                }
            }
            if (side > 0) {
                auto mode = wet ? Always : Mobile;
                loft(RightGrip, {Skin, Flesh, mode}, .249, segments(9, 6, 4),
                     {{.734, .024, -.024, .024, 2, .8},
                      {.744, .038, -.035, .032, 0},
                      {.768, .041, -.039, .046, 2},
                      {.798, .038, -.038, .032, 0},
                      {.812, .029, -.023, .026, 2}},
                     Squared, true);
                if (close()) {
                    oval(RightGrip, {Skin, Flesh, mode}, {.225, .802, -.028}, {.023, .014, .017}, 6);
                    for (int j = 0; j < 3; ++j) {
                        double y = .752 + .016 * j;
                        stroke(RightGrip, {Skin, Flesh, mode, .55f}, {.222, y, -.034},
                               {.264, y + .003, -.039}, .0017, 3);
                    }
                    if (!wet) {
                        loft(RightGrip, {Dark, Leather, Mobile}, .226, 8,
                             {{.737, .038, -.013, .001}, {.878, .038, .027, .039}}, Squared, true);
                        panel(RightGrip, {Silver, Screen, Mobile}, {.193, .748, .005}, {.259, .748, .005},
                              {.259, .870, .039}, {.193, .870, .039});
                    }
                }
            }
        }
    }

    void jacket() {
        int n = segments(18, 10, 6);
        if (cut == 1) {
            // Belted trench with a flaring hem and a wrapped scarf.
            loft(Chest, {Outer}, 0, n,
                 {{.664, .244, -.175, .189, 2, .72},
                  {.691, .236, -.173, .187, 1},
                  {.804, .218, -.137, .157, 1},
                  {.91, .206, -.133, .158, 2},
                  {1.016, .184, -.118, .138, 1},
                  {1.076, .163, -.113, .108, 2, .79},
                  {1.127, .157, -.111, .108, 1, .83},
                  {1.236, .174, -.133, .118, 2},
                  {1.311, .189, -.157, .114, 1},
                  {1.37, .196, -.125, .104, 1},
                  {1.419, .185, -.096, .103, 2, .78},
                  {1.461, .084, -.069, .083, 2, .61}},
                 Folds, true);
            if (lod < 2) {
                loft(Chest, {Bag, Leather}, 0, n,
                     {{1.072, .17, -.118, .12, 2, .77}, {1.112, .167, -.12, .118}});
                if (close())
                    panel(Chest, {Silver, Metal}, {-.026, 1.074, -.122}, {-.026, 1.109, -.123},
                          {.027, 1.109, -.123}, {.027, 1.074, -.122});
            }
            loft(Chest, {Lining, Rib}, 0, n,
                 {{1.381, .069, -.116, .098, 2, .73},
                  {1.427, .122, -.123, .119, 1},
                  {1.466, .109, -.112, .111, 2},
                  {1.507, .087, -.093, .088, 2}},
                 Hood, true);
            if (lod < 2)
                loft(Chest, {Lining, Rib}, -.047, segments(9, 5, 4),
                     {{1.19, .037, -.157, -.144, 2, .81},
                      {1.292, .052, -.172, -.146},
                      {1.361, .048, -.153, -.13},
                      {1.461, .042, -.122, -.095}},
                     Squared, true);
        } else {
            bool shortCoat = cut == 0 || cut == 3;
            double hem = cut == 2 ? .817 : cut == 3 ? .951 : .914;
            loft(Chest, {Outer, cut == 2 ? Suits : Cloth}, 0, n,
                 {{hem, .195, -.138, .151, 2, .74},
                  {hem + .019, .198, -.135, .151, 0, .92},
                  {hem + .064, .197, -.129, .143, 1, .87},
                  {1.067, shortCoat ? .195 : .18, -.128, .126, 2},
                  {1.149, .181, -.131, .134, 1},
                  {1.264, .199, -.143, .13, 2},
                  {1.335, .21, -.145, .119, 1},
                  {1.387, .217, -.121, .126, 1},
                  {1.424, .195, -.092, .1, 2},
                  {1.46, .111, -.076, .089, 1, .84},
                  {1.469, .069, -.069, .071, 2, .68}},
                 Folds, true);
            if (cut == 0) {
                loft(Chest, {Outer, Rib, Always, .9f}, 0, n,
                     {{1.367, .121, -.081, .116, 2, .56},
                      {1.394, .151, -.115, .17, 2, .79},
                      {1.443, .14, -.109, .142, 1},
                      {1.477, .094, -.093, .126, 2}},
                     Hood, true);
                if (close()) {
                    for (double s : {-1., 1.}) {
                        stroke(Chest, {Lining, Rib}, {s * .059, 1.414, -.101}, {s * .054, 1.266, -.153},
                               .004);
                        stroke(Chest, {Dark, Leather}, {s * .15, 1.132, -.089}, {s * .098, .989, -.123},
                               .007);
                    }
                }
            } else {
                // Inset contrasting shirt, lapel rolls and shirt collar.
                if (lod < 2) {
                    loft(Chest, {Lining}, 0, segments(10, 6, 4),
                         {{cut == 2 ? 1.156 : 1.032, .014, -.143, -.104},
                          {1.281, .045, -.155, -.103},
                          {1.368, .078, -.14, -.083},
                          {1.434, .073, -.109, -.057},
                          {1.47, .051, -.085, -.042}},
                         Squared);
                    for (double s : {-1., 1.}) {
                        panel(Chest, {Outer, Suits, Always, 1.29f}, {s * .009, 1.152, -.142},
                              {s * .108, 1.351, -.139}, {s * .084, 1.384, -.131}, {s * .046, 1.292, -.154});
                        panel(Chest, {Outer, Suits, Always, .96f}, {s * .047, 1.296, -.155},
                              {s * .131, 1.407, -.091}, {s * .074, 1.46, -.086}, {s * .065, 1.393, -.129});
                        panel(Chest, {Lining, Cloth, Always, .87f}, {s * .031, 1.361, -.144},
                              {s * .066, 1.419, -.124}, {s * .048, 1.47, -.087}, {.0, 1.416, -.12});
                    }
                    if (cut == 2) {
                        loft(Chest, {Bag, Rib}, 0, segments(8, 4, 4),
                             {{1.173, .004, -.153, -.14},
                              {1.207, .017, -.164, -.149},
                              {1.291, .015, -.165, -.149},
                              {1.354, .012, -.154, -.139},
                              {1.383, .010, -.151, -.134},
                              {1.396, .018, -.152, -.126},
                              {1.409, .014, -.14, -.124}},
                             Squared, true);
                    }
                }
            }
            if (close()) {
                stroke(Chest, {Dark, Leather}, {0, hem + .014, -.138}, {0, 1.076, -.132}, .004);
                if (cut == 0) {
                    stroke(Chest, {Dark, Leather}, {0, 1.076, -.132}, {0, 1.321, -.15}, .004);
                    stroke(Chest, {Dark, Leather}, {0, 1.321, -.15}, {0, 1.412, -.115}, .004);
                } else
                    for (double y : {.995, 1.076, 1.154})
                        oval(Chest, {Dark, Leather}, {.009, y, -.136}, {.009, .009, .005}, 5);
            }
        }
    }

    void luggage() {
        const Paint leather{Bag, Leather, Carry}, seam{Dark, Leather, Carry, .87f};
        if (cut == 0) {
            loft(Chest, leather, 0, segments(12, 8, 5),
                 {{.965, .102, .091, .249, 2, .58},
                  {1.002, .142, .092, .277, 1, .83},
                  {1.128, .152, .084, .298, 2},
                  {1.299, .143, .092, .266, 2},
                  {1.381, .112, .091, .231, 1},
                  {1.407, .068, .092, .201, 2}},
                 Squared, true);
            if (lod < 2) {
                loft(Chest, {Bag, Cloth, Carry, 1.24f}, 0, segments(10, 6, 4),
                     {{1.028, .108, .247, .293, 2, .64}, {1.178, .11, .241, .316}, {1.203, .093, .247, .303}},
                     Squared, true);
                for (double s : {-1., 1.}) {
                    stroke(Chest, leather, {s * .121, 1.336, .158}, {s * .131, 1.46, .001}, .021);
                    stroke(Chest, leather, {s * .131, 1.46, .001}, {s * .14, 1.357, -.103}, .02);
                    stroke(Chest, leather, {s * .14, 1.357, -.103}, {s * .157, 1.243, -.096}, .021);
                    stroke(Chest, leather, {s * .157, 1.243, -.096}, {s * .192, 1.126, -.034}, .02);
                    if (close()) {
                        stroke(Chest, seam, {s * .113, 1.024, .25}, {s * .118, 1.32, .221}, .006);
                        stroke(Chest, {Silver, Metal, Carry}, {s * .085, 1.2, .311}, {s * .084, 1.169, .319},
                               .005);
                    }
                }
            }
        } else if (cut == 1) {
            loft(Chest, leather, -.165, segments(10, 6, 4),
                 {{.813, .099, .045, .18, 2, .7},
                  {.838, .12, .04, .197, 1},
                  {1.014, .118, .025, .186, 2},
                  {1.052, .097, .042, .171, 1}},
                 Squared, true);
            if (lod < 2) {
                stroke(Chest, leather, {.122, 1.456, .007}, {.099, 1.338, -.133}, .015);
                stroke(Chest, leather, {.099, 1.338, -.133}, {-.077, 1.182, -.153}, .015);
                stroke(Chest, leather, {-.077, 1.182, -.153}, {-.187, 1.052, -.013}, .015);
                stroke(Chest, leather, {-.187, 1.052, -.013}, {-.184, 1.022, .127}, .015);
                stroke(Chest, leather, {.122, 1.456, .007}, {.073, 1.294, .127}, .015);
                stroke(Chest, leather, {.073, 1.294, .127}, {-.15, 1.017, .148}, .015);
                if (close()) {
                    stroke(Chest, seam, {-.269, .969, .189}, {-.076, .969, .189}, .005);
                    oval(Chest, {Silver, Metal, Carry}, {-.17, .963, .198}, {.014, .012, .005}, 6);
                }
            }
        } else {
            bool brief = cut == 2;
            double top = brief ? .687 : .564;
            loft(LeftGrip, brief ? leather : Paint{Lining, Cloth, Carry}, -.29, segments(12, 7, 4),
                 {{brief ? .402 : .283, .058, brief ? -.198 : -.133, brief ? .227 : .156, 2, .69},
                  {top - .032, .073, brief ? -.203 : -.147, brief ? .231 : .173, 1},
                  {top, .059, brief ? -.199 : -.149, brief ? .224 : .172, 2}},
                 Squared, true);
            for (double s : {-1., 1.}) {
                if (lod == 2) {
                    panel(LeftGrip, leather, {-.294, top - .009, s * .095}, {-.294, .823, .011},
                          {-.268, .823, -.011}, {-.268, top - .009, s * .07});
                    continue;
                }
                stroke(LeftGrip, leather, {-.274, .768, 0}, {-.29, top - .009, s * (brief ? .078 : .10)},
                       brief ? .009 : .006);
                if (close() && brief) {
                    stroke(LeftGrip, seam, {-.365, .402, s * .108}, {-.365, top, s * .108}, .009);
                    stroke(LeftGrip, {Silver, Metal, Carry}, {-.37, .581, s * .108}, {-.37, .611, s * .108},
                           .009);
                }
            }
        }
    }

    void umbrella() {
        // The canopy and pole live in the gripping hand's frame. The
        // shallow parabola, scalloped hem and stressed gores are genuine
        // two-sided geometry. The underside has ribs and sliding braces.
        const Paint tube{Silver, Metal, Always, .68f}, edge{Dark, Leather};
        Vec3 handle{.25, .769, 0}, crown{.137, 1.605, .182};
        Vec3 axis = unit(crown - handle), east = unit(architecture::cross(axis, {0, 0, 1}));
        Vec3 south = architecture::cross(east, axis);
        stroke(Shade, tube, handle - axis * .098, crown + axis * .036, .006, segments(7, 5, 3));
        stroke(Shade, edge, handle - axis * .102, handle + axis * .042, .012, segments(8, 5, 3));
        if (close()) {
            stroke(Shade, edge, crown - axis * .009, crown + axis * .049, .014);
            Vec3 prev = handle - axis * .101;
            for (int i = 1; i <= 8; ++i) {
                double a = architecture::pi * i / 8;
                Vec3 p = handle - axis * (.101 + .045 * std::sin(a)) + south * (.045 * (1 - std::cos(a)));
                stroke(Shade, edge, prev, p, .012);
                prev = p;
            }
        }
        int radial = segments(6, 3, 2), panels = segments(6, 3, 1), n = 8 * panels;
        uint32_t center = next();
        vertex(crown, axis, Shade, {Canopy, Nylon}, 1, 0);
        for (int j = 1; j <= radial; ++j) {
            double f = double(j) / radial;
            auto first = next();
            for (int i = 0; i < n; ++i) {
                double a = 2 * architecture::pi * i / n, b = double(i % panels) / panels;
                double scallop = 4 * b * (1 - b);
                auto u = east * std::cos(a) + south * std::sin(a);
                auto v = south * std::cos(a) - east * std::sin(a);
                double radius = f * (.569 - .037 * scallop * f);
                double drop = (.207 - .025 * scallop) * std::pow(f, 2.32);
                auto q = crown + u * radius - axis * drop;
                auto normal = unit(axis + u * (.846 * std::pow(f, 1.32)) + v * (.079 * f * std::sin(8 * a)));
                vertex(q, normal, Shade, {Canopy, Nylon}, .88 + .12 * scallop, f);
                uint32_t m = first + i, k = first + (i + 1) % n;
                if (j == 1)
                    tri(center, k, m);
                else
                    quad(m - n, k - n, k, m);
            }
        }
        if (lod < 2) {
            auto first = center + 1;
            for (int i = 0; i < n; ++i) {
                Vec3 prev = crown - axis * .004;
                auto at = [&](int j, int k) {
                    auto& v = mesh.vertices[first + (j - 1) * n + (k % n)];
                    return Vec3{v.x, v.y, v.z} - axis * .0035;
                };
                if (i % panels == 0)
                    for (int j = 1; j <= radial; ++j) {
                        auto p = at(j, i);
                        if (close())
                            stroke(Shade, edge, prev, p, .0035, 4);
                        if (j == radial / 2)
                            stroke(Shade, tube, crown - axis * .24, p, .0034, 4);
                        prev = p;
                    }
                if (close())
                    stroke(Shade, edge, at(radial, i), at(radial, i + 1), .0037, 4);
            }
        }
    }

    Landmark make() {
        mesh.name = wet ? "Walker with umbrella" : "Pedestrian";
        lower();
        jacket();
        head();
        sleeves();
        luggage();
        if (wet)
            umbrella();
        return std::move(mesh);
    }
};
} // namespace

std::vector<Landmark> pedestrianModels() {
    std::vector<Landmark> models;
    models.reserve(pedestrianModelCount);
    for (bool wet : {false, true})
        for (unsigned cut = 0; cut < 4; ++cut)
            for (int lod = 0; lod < 3; ++lod)
                models.push_back(Artist{{}, cut, lod, wet}.make());
    return models;
}
} // namespace frog
