#ifndef FROG_BAY_STREETS
#define FROG_BAY_STREETS
#include "city_surface.glsl"

// The optional BST1 prefix in StreetData contains metres east and south in
// the same tangent chart as bayPosition(). See src/bay_streets.hpp.
const uint sfService = 0u, sfMinor = 1u, sfTertiary = 2u, sfSecondary = 3u, sfPrimary = 4u, sfTrunk = 5u,
           sfMotorway = 6u, sfTrack = 7u, sfBus = 8u, sfRail = 9u;
struct BayLane {
    vec2 axis;    // along the mapped direction of travel
    vec2 outward; // from pavement towards the sidewalk, including corner returns
    float edge;   // positive outside the carriageway
    float across; // positive on the right
    float along;  // phase at the first endpoint plus distance from it
    float radius;
    float approach; // distance from the transverse curb on the nearest crossing street
    float inbound;  // positive on the approach side of a crossing
    float inside;   // distance from nearest endpoint, negative in round caps
    float seed;
    uint kind;
    uint id;
    float reading; // along the curb, left to right for a pedestrian facing the road
    vec2 room;     // distance to the no-furniture area at each endpoint
    bool oneWay;
    float rail; // nearest transit centre, even if a wider lane wins
};

bool sfUrban(uint kind) {
    return kind >= sfMinor && kind <= sfPrimary;
}
float sfWalk(uint kind) {
    return sfUrban(kind) ? (kind >= sfSecondary ? 3.90 : 3.35) : .38;
}

BayLane bayLane(vec2 p) {
    BayLane lane = BayLane(vec2(1., 0.), vec2(0., 1.), 1e4, 0., 0., 1., 1e4, 0., 0., 0., sfService, 0u, 1.,
                           vec2(0.), false, 1e4);
    if (atlas.geometry.y == 0u || any(greaterThanEqual(abs(p), vec2(12288.))))
        return lane;
    uvec2 cell = uvec2(floor((p + 12288.) / 24.));
    uint page = streetData[streetData[3] + (cell.y / 16u) * 64u + cell.x / 16u];
    if (page == 0u)
        return lane;
    uint slot = page + (cell.y % 16u) * 16u + cell.x % 16u;
    uint stop = streetData[slot + 1u];
    float other = 1e4;
    vec2 acrossRoad = vec2(0.);
    for (uint i = streetData[slot]; i < stop; ++i) {
        uint id = streetData[i];
        uint base = 8u + 5u * id;
        vec2 a = vec2(ivec2(streetData[base], streetData[base + 1u])) / 32.;
        int raw = int(streetData[base + 2u]);
        vec2 d = vec2(bitfieldExtract(raw, 0, 16), bitfieldExtract(raw, 16, 16)) / 32.;
        uint style = streetData[base + 3u];
        uint kind = (style >> 8u) & 15u;
        float radius = float(style & 255u) * .1;
        float span = length(d);
        vec2 axis = d / span;
        float t = dot(p - a, axis);
        vec2 delta = p - a - axis * clamp(t, 0., span);
        float distanceM = length(delta);
        if (kind >= sfRail)
            lane.rail = min(lane.rail, distanceM);
        float edge = distanceM - radius;
        if (edge > (sfUrban(kind) ? 10. : .86))
            continue;
        // At a city corner blend only the two distinct road directions.
        // Adjacent segments of the same polyline cannot widen a straight curb.
        bool corner = sfUrban(kind) && sfUrban(lane.kind) && abs(dot(lane.axis, axis)) < .81;
        if (edge >= lane.edge) {
            if (corner && edge < other) {
                other = edge;
                acrossRoad = delta / max(.001, distanceM);
            }
            continue;
        }
        if (corner) {
            other = lane.edge;
            acrossRoad = lane.outward;
        }
        lane.axis = axis;
        lane.outward = delta / max(.001, distanceM);
        lane.edge = edge;
        lane.radius = radius;
        lane.across = dot(p - a, vec2(-axis.y, axis.x));
        lane.along = t + float(style >> 16u) / 64.;
        lane.kind = kind;
        lane.id = id;
        lane.oneWay = (style & 4096u) != 0u;
        uint extra = streetData[base + 4u];
        lane.seed = float(extra >> 16u) / 65535.;
        // Junction metadata exists only at a geometric meeting of at
        // least three street arms. A tile split is never a new crossing.
        float ja = float(extra & 255u) * .1;
        float jb = float((extra >> 8u) & 255u) * .1;
        float before = ja > 0. ? t - ja : 1e4;
        float after = jb > 0. ? span - t - jb : 1e4;
        lane.approach = min(before, after);
        lane.reading = sign(lane.across) * (after < before ? -1. : 1.);
        lane.inbound =
            lane.oneWay ? (after < before ? 1. : -1.) : (after < before ? lane.across : -lane.across);
        lane.inside = min(t, span - t);
        lane.room = vec2(ja > 0. ? before - 5.35 : t, jb > 0. ? after - 5.35 : span - t);
        if (ja + jb > 0. && span < ja + jb + 6.) {
            lane.approach = -1.;
            lane.inbound = -1.;
        }
    }
    if (sfUrban(lane.kind) && lane.edge > -1.25 && lane.edge < 2.5) {
        float w = clamp(1. - (other - lane.edge) / 2.32, 0., 1.);
        float roll = smoothstep(-1.25, -.36, lane.edge) * (1. - smoothstep(1., 2.5, lane.edge));
        lane.edge -= .58 * w * w * roll;
        lane.outward = mix(lane.outward, acrossRoad, .5 * w * roll);
    }
    return lane;
}
#endif
