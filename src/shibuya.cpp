#include "shibuya.hpp"
#include <algorithm>
#include <cmath>

namespace frog::shibuya {
namespace {
Point operator+(Point a, Point b) {
    return {a.x + b.x, a.z + b.z};
}
Point operator-(Point a, Point b) {
    return {a.x - b.x, a.z - b.z};
}
Point operator*(Point a, float b) {
    return {a.x * b, a.z * b};
}
Point normal(Point a) {
    return {-a.z, a.x};
}
Point direction(Point a) {
    return a * (1.f / std::hypot(a.x, a.z));
}

// A 2021 survey reported (37,10,4), (44,3,3), (33,3,3) seconds for
// walk, through traffic, and the other axis. The phase is local to the
// junction, fully reproducible on seek and independent of draw order.
bool horizontal(Arm a) {
    return a == Arm::west || a == Arm::east;
}
double release(Arm a) {
    return horizontal(a) ? 51. : 101.;
}
float hold(Arm a) {
    switch (a) {
    case Arm::west:
        return 42.f;
    case Arm::east:
        return 28.f;
    case Arm::north:
        return 32.f;
    default:
        return 34.f;
    }
}

float ramp(float lo, float hi, float t) {
    float x = std::clamp((t - lo) / (hi - lo), 0.f, 1.f);
    return x * x * (3 - 2 * x);
}
float rolling(float t) {
    constexpr float acceleration = 4.f;
    return t < 0 ? 0.f : t < acceleration ? .5f * t * t / acceleration : t - .5f * acceleration;
}

struct Walk {
    Point center, axis;
    float halfLength;
    int lanes, rows;
    float shift, delay;
};
// Same centre lines as the finished paint in shaders/shibuya.glsl.
// Separate streams reserve space even for open umbrellas. People in a
// line approach the far kerb in their original order, with the front
// person continuing farthest onto the new footway.
constexpr Walk walks[]{{{2.68f, 3.62f}, {.561f, .828f}, 15.39f, 8, 5, .61f, 1},
                       {{9.68f, -14.55f}, {.982f, .189f}, 7.92f, 7, 3, -.29f, 3},
                       {{21.85f, 6.08f}, {-.132f, .991f}, 8.86f, 5, 4, -.33f, 2},
                       {{-26.77f, -1.9f}, {-.169f, .986f}, 6.97f, 5, 4, .0f, 2},
                       {{-7.6f, 20.33f}, {.982f, .189f}, 7.43f, 4, 4, .0f, 4}};
constexpr int capacity() {
    int n = 0;
    for (auto w : walks)
        n += w.lanes * w.rows;
    return n;
}
static_assert(capacity() <= 160);
} // namespace

Point origin(Geo tileCenter) {
    return {float((junction.lon - tileCenter.lon) * radius * rad * std::cos(tileCenter.lat * rad)),
            float((tileCenter.lat - junction.lat) * radius * rad)};
}

bool green(Arm a, double seconds) {
    double t = seconds - cycle * std::floor(seconds / cycle);
    return a != Arm::none && t >= release(a) && t < release(a) + (horizontal(a) ? 44 : 33);
}
Arm approach(Point p, Point tangent) {
    if (std::abs(p.x - 4.54f) > 4.f || std::abs(p.z - 5.39f) > 4.f)
        return Arm::none;
    if (std::abs(tangent.x) > std::abs(tangent.z))
        return tangent.x > 0 ? Arm::west : Arm::east;
    return tangent.z > 0 ? Arm::north : Arm::south;
}

Traffic cars(Arm a, double seconds) {
    Traffic out{};
    double wave = std::floor((seconds - release(a)) / cycle);
    constexpr float speed = 8.79f;
    for (int k = -1; k <= 1; ++k) {
        double index = wave + k;
        float clock = float(seconds - release(a) - cycle * index);
        for (unsigned i = 0; i < fleet; ++i) {
            float stop = hold(a) + float(i) * 7.83f + (i ? 4.3f : 0.f);
            float arrive = -76.f + float(i) * 9.8f;
            float leave = 1.13f * float(i) + (a == Arm::east || a == Arm::south ? .57f : .14f);
            float distance = -stop + speed * (rolling(clock - leave) - rolling(arrive - clock));
            // Keep the predecessor and successor alive on their respective
            // reaches. At a phase wrap, the outside pair is beyond the tile.
            uint32_t seq = uint32_t(int64_t(index)) * fleet + i;
            out[(k + 1) * fleet + i] = {distance, seq, i == 0};
        }
    }
    return out;
}

street::Pose align(Arm a, float distance, street::Pose raw) {
    // The station plaza has a spurious through route in the source
    // vectors. Both directions follow the surveyed gutter, reconnecting
    // continuously where the mapped approaches enter the next block.
    float amount = 1.f - ramp(23.f, 63.f, std::abs(distance));
    float u = std::clamp((std::abs(distance) - 23.f) / 40.f, 0.f, 1.f);
    float rate = (distance < 0.f ? 1.f : -1.f) * 6.f * u * (1.f - u) / 40.f;
    if (horizontal(a)) {
        raw.center.z -= 3.f * amount;
        raw.front = direction(raw.front - Point{0., 3.f * rate});
        return raw;
    }
    Point heading = direction({-.46f, .889f}) * (a == Arm::south ? -1.f : 1.f);
    Point target = Point{1.6f, 2.2f} + heading * distance - normal(heading) * 2.63f;
    // Include the derivative of the blend as the lane bends back onto
    // the survey. Simply blending headings skews the wheels sideways.
    Point offset = target - raw.center;
    return {raw.center + offset * amount,
            direction(raw.front + (heading - raw.front) * amount + offset * rate)};
}

Crowd crossing(double seconds) {
    Crowd out{};
    double span = seconds - 2. * cycle * std::floor(seconds / (2. * cycle));
    bool reverse = span >= cycle;
    float now = float(span - (reverse ? cycle : 0.));
    uint32_t lane = 0;
    for (auto w : walks) {
        Point axis = direction(w.axis);
        for (int i = 0; i < w.lanes; ++i, ++lane) {
            Point shift = normal(axis) * (w.shift + 1.22f * (i - .5f * (w.lanes - 1)));
            float sign = (lane & 1u) ? -1.f : 1.f;
            if (reverse)
                sign = -sign;
            float start = w.delay + float((lane * 73u + 9u) % 17u) * .51f;
            float speed = 1.24f + .031f * ((lane * 31u) % 8u);
            constexpr float spacing = 1.24f, setback = 1.38f;
            float length = 2.f * (w.halfLength + setback) + (w.rows - 1) * spacing;
            constexpr float ease = .77f;
            float t = now - start, travel = length / speed;
            float begin = std::clamp(t, 0.f, ease), end = std::clamp(t - travel, 0.f, ease);
            float moved =
                speed * (.5f * (begin * begin - end * end) / ease + std::clamp(t - ease, 0.f, travel));
            // Alternate rows don't exchange places on the next cycle.
            // A gentle turn during the wait prepares the return trip.
            float turn = 3.14159265f * ramp(44.f + float(lane % 13), 46.6f + float(lane % 13), now);
            auto forward = axis * sign;
            constexpr float pi = float(180. * rad);
            float phase = pi * moved / length;
            float spread = std::sin(phase);
            float moving = (begin - end) / ease;
            for (int j = 0; j < w.rows; j++) {
                uint32_t id = lane * 19u + j;
                int row = reverse ? w.rows - j - 1 : j;
                // Hold back an irregular distance at each end, then loosen
                // the spacing in motion without changing the row order.
                float drift = (int((id * 37u) % 17u) - 8) * .012f;
                float forwardStep = (moved - w.halfLength - setback - row * spacing);
                // Each group opens out as it crosses, slowing at the far
                // curb. The lateral bend is a function of position, so
                // opposite streams remain parallel as they pass.
                float variation = std::sin(float(lane) * .92f + .41f * float(id));
                float stretch = (.5f * (w.rows - 1) - row) * .83f + .31f * variation;
                float distance = forwardStep + (reverse ? -1.f : 1.f) * drift + stretch * spread * spread;
                float scatter = (int((id * 47) % 11) - 5) * .013f;
                float bend = .27f * distance * sign;
                float sway = .18f * std::sin(bend);
                Point p = w.center + shift + forward * distance + normal(axis) * (scatter + sway);
                float look = turn + moving * .049f * std::cos(bend) + (1.f - moving) * .36f * variation;
                auto facing = forward * std::cos(look) + normal(forward) * std::sin(look);
                float stride = moved + stretch * spread * spread;
                out.people[out.count++] = {p, facing, stride, moving, id};
            }
        }
    }
    return out;
}
} // namespace frog::shibuya
