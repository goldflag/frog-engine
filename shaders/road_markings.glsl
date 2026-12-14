#ifndef FROG_ROAD_MARKINGS
#define FROG_ROAD_MARKINGS
#include "road_tools.glsl"
#include "oxford.glsl"

// Match the three region bits in the GPU swatch from street_paint.cpp.
const uint britishRoad = 1u, frenchRoad = 2u, americanRoad = 3u, japaneseRoad = 4u, italianRoad = 5u,
           europeanRoad = 6u;
uint roadRegion(RoadPoint lane) {
    return (lane.seed >> 8u) & 7u;
}

struct Approach {
    float distanceM; // positive past the end of the transverse carriageway
    float incoming;  // positive on the stop line's side of the centre
    float skew;
    bool marked;
    bool mainRoad;
};
const Approach noApproach = Approach(1.e4, 0., 0., false, false);

Approach roadApproach(RoadPoint lane, vec2 mt) {
    uint count = (lane.seed >> 12u) & 7u;
    if (count == 0u)
        return noApproach;
    uint slot = vectorPage(mt);
    if (slot == missingPage)
        return noApproach;
    uint base = atlas.geometry.y + slot * streetStride + 262144u + (lane.seed >> 15u);
    // Travel on the left in Japan and Britain. For a one-way segment
    // both lanes stop on approach to the far end.
    uint region = roadRegion(lane);
    float toward = region == britishRoad || region == japaneseRoad ? -lane.across : lane.across;
    if ((lane.style & 4096u) != 0u)
        toward = 9.;
    Approach best = noApproach;
    for (uint i = 0u; i < count; ++i) {
        uint record = streetData[base + i];
        float center = float(record & 65535u) * .125 - 32.;
        float width = float((record >> 16u) & 127u) * .10;
        float skew = (float((record >> 23u) & 31u) - 16.) * .0625;
        float along = lane.start - center - lane.across * skew;
        float d = abs(along) - width;
        if (d < best.distanceM) {
            bool clear = (record & (along < 0. ? 268435456u : 536870912u)) != 0u;
            best = Approach(d, along < 0. ? toward : -toward, skew, clear, (record & 1073741824u) != 0u);
        }
    }
    return best;
}

float crossHalfWidth(uint region, Approach entry, RoadPoint lane) {
    if (region == japaneseRoad && lane.radius > 4.9)
        return entry.mainRoad ? 2.42 : 1.93;
    return entry.mainRoad ? 1.86 : 1.48;
}
float crossingCentre(float halfWidth) {
    return .72 + halfWidth;
}

// Narrow straight-ahead arrows, with spread wings, tapering tip and
// stub. The axis follows traffic. Signs and regulatory paint are inferred.
float roadArrow(float lateral, float ahead, vec2 aa) {
    float leaf = roadBand(abs(lateral) - .41 * (1.28 - ahead), .095, aa.x + .41 * aa.y);
    leaf *= roadBand(ahead - .71, .63, aa.y);
    float shaft = roadBand(lateral, .11, aa.x) * roadBand(ahead + .56, 1.71, aa.y);
    return max(shaft, leaf);
}

// Keep stripes out of a junction, even if there is no room on a narrow
// median for a second crossing. Preserve the tyre tracks through worn paint.
vec3 markRoad(vec3 base, RoadPoint lane, Approach arm, vec2 aa, float halfWalk, float wear, float rubber) {
    uint region = roadRegion(lane);
    bool uk = region == britishRoad, us = region == americanRoad, jp = region == japaneseRoad;
    bool oneWay = (lane.style & 4096u) != 0u;
    bool runway = (lane.style & 16384u) != 0u;
    bool freeway = (lane.style & 32768u) != 0u;
    bool wide = lane.radius > 5.3;
    bool street = !freeway && !runway;
    bool local = lane.radius < 4.1;
    float x = lane.across;
    float t = lane.along;
    float d = arm.distanceM;
    float w = aa.y + abs(arm.skew) * aa.x;
    float radius = lane.radius;
    float edge = abs(x) - radius;
    float white = 0., amber = 0.;
    float crossing = crossingCentre(halfWalk);
    float stop = crossing + halfWalk + 1.06;
    float setback = arm.marked ? stop + .45 : .82;
    float before = smoothstep(setback - w, setback + w, d) * smoothstep(-.34, .0, lane.inside);
    float dash = roadJoint(t, uk ? 6.4 : 8., uk ? .97 : 1.43, aa.y);
    if (runway) {
        if (radius < 13.) {
            float centre = roadBand(x,.099,aa.x);
            float pair = roadBand(abs(edge+.50)-.155,.077,aa.x);
            amber = max(centre,pair);
            base *= 1.-.37*roadBand(x,.20,aa.x);
        } else {
            white = max(roadBand(x, .43, aa.x) * roadJoint(t,64.,15.,aa.y),
                        roadBand(edge + .45, .22, aa.x));
        }
    } else {
        bool quiet = local && !wide;
        if (!oneWay) {
            if (us && (!quiet || arm.mainRoad))
                amber = roadBand(abs(x) - .127, .051, aa.x);
            else if (jp && !quiet)
                amber = roadBand(x, .078, aa.x);
            else if (!quiet)
                white = roadBand(x, .061, aa.x) * (freeway || us ? 1. : dash);
        } else if (!quiet) {
            white = roadBand(x, .061, aa.x) * dash;
        }
        if (wide) {
            float split = abs(x) - radius * .5;
            float laneDash = jp ? mix(dash, 1., 1. - smoothstep(14., 21., d)) : dash;
            white = max(white, roadBand(split, .067, aa.x) * laneDash);
        }
        if (freeway || (jp && !local))
            white = max(white, roadBand(edge + .32, .072, aa.x));
        if (uk && street) {
            // Short end bars close no-parking pairs near the crosswalk.
            float restriction = roadBand(abs(edge + .496) - .088, .042, aa.x);
            float cap = roadBand(d - setback - .09, .064, w) * roadBand(edge + .496, .135, aa.x);
            amber = max(amber, max(restriction, cap));
        } else if (region == frenchRoad && !local) {
            float tick = roadBand(edge + 1.99, .045, aa.x) * roadJoint(t, 4., .31, aa.y);
            tick = max(tick, roadBand(edge + 1.69, .32, aa.x) * roadJoint(t, 4., .049, aa.y));
            white = max(white, tick * smoothstep(7., 8.5, d));
        }
        white *= before;
        amber *= before;
    }
    if (street && arm.marked && d > -.44 && d < stop + 1.6) {
        float reach = roadBand(x, radius - .47, aa.x);
        float bars = 0.;
        float zone = d - crossing;
        if (uk) {
            // Rows of discrete studs indicate a signalised crossing.
            float studs = roadJoint(x, .54, .053, aa.x) * roadBand(abs(zone) - halfWalk, .052, w);
            float pave = roadBand(zone, halfWalk, w);
            base = mix(base, vec3(.145, .138, .126) * (1. + .32 * wear), .61 * pave);
            bars = studs;
            if (abs(edge + .71) < .25 && abs(zone) < 1.43) {
                float view = oneWay ? -sign(x) * sign(arm.incoming) : sign(arm.incoming);
                float label = londonWarning(vec2(view * zone, edge + .71), max(aa.x, w), oneWay && x > 0.);
                white = max(white, label);
            }
        } else {
            float period = us ? 1.12 : jp ? .93 : .98;
            float stripes = roadJoint(x, period, us ? .243 : jp ? .223 : .251, aa.x);
            bars = stripes * roadBand(zone, halfWalk, w);
            if (us && local && !arm.mainRoad)
                bars = roadBand(abs(zone) - halfWalk, .102, w);
        }
        float approach = smoothstep(-aa.x, aa.x, arm.incoming);
        float bar = roadBand(d - stop, jp ? .205 : us ? .165 : .134, w) * approach;
        if (region == frenchRoad)
            bar *= roadJoint(x, 1., .268, aa.x);
        white = max(white, max(bar, bars) * reach);
    }
    if (jp && wide && arm.marked && d > 8. && d < 21.) {
        float pitch = radius * .5;
        float center = abs(abs(x) - pitch) - pitch * .5;
        float forward = roadArrow(center, 15. - d, vec2(aa.x, w));
        white = max(white, forward * smoothstep(-aa.x, aa.x, arm.incoming));
    }
    float erosion = clamp(.714 + .74 * wear - .224 * rubber, .036, .965);
    vec3 yellow = jp ? vec3(.58, .263, .051) : uk ? vec3(.574, .393, .068) : vec3(.633, .382, .055);
    base = mix(base, yellow, amber * erosion);
    return mix(base, vec3(.638, .632, .598), white * erosion);
}
#endif
