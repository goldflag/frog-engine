#ifndef FROG_SHIBUYA
#define FROG_SHIBUYA

// Offset from the scramble in east/south metres. Subtract the integer
// z14 cell before the fraction so the far side of Tokyo keeps full local
// precision. Keep the ordinary city surface everywhere outside the block.
vec2 scrambleOffset(vec2 mt) {
    precise vec2 tile = vec2(14549., 6452.) - 2. * frame.mercator.xy;
    precise vec2 localMetres = (mt - tile - vec2(.92593351, .87471236)) * 1985.128;
    return localMetres;
}

float scrambleDistance(vec2 p, vec2 a, vec2 b, float start, float end) {
    vec2 axis = b - a;
    float u = clamp(dot(p - a, axis) / dot(axis, axis), 0., 1.);
    return length(p - (a + u * axis)) - mix(start, end, u);
}

// Crosswalk paint repeats along the walk. The ends stop at the gutter
// beside the yellow warning blocks, leaving a pedestrian waiting area.
vec2 scrambleWalk(vec2 p, vec2 center, vec2 dir, vec2 halfSize, float aa) {
    vec2 d = p - center;
    vec2 q = vec2(dot(dir, d), dot(vec2(-dir.y, dir.x), d));
    vec2 clearance = halfSize - abs(q);
    float bound = min(clearance.x, clearance.y);
    float bars = repeatingJoint(q.x, .95, .231, aa);
    float tactile = paintStrip(clearance.x + .92, .285, aa);
    tactile *= smoothstep(-aa, aa, clearance.y - .25);
    vec2 bump = fract(q / .058) - .5;
    float dots = smoothstep(.16, .39, length(bump));
    tactile *= 1. - .23 * dots * (1. - smoothstep(.006, .033, aa));
    return vec2(bars * smoothstep(-aa, aa, bound), tactile);
}

// Crossings and curb positions interpreted from GSI aerial photography.
// The vector streets in this cell put traffic on approximate centre lines
// and understate the junction area. This also fills the gaps between ways.
void scrambleJunction(vec2 p, float scale, float aa, inout RoadPoint lane, out vec2 stripes) {
    float width = min(scrambleDistance(p, vec2(-54., -2.8), vec2(5., 2.), 6.3, 10.3),
                      scrambleDistance(p, vec2(5., 2.), vec2(57., 7.7), 10.3, 7.8));
    width = min(width, scrambleDistance(p, vec2(6., 1.), vec2(18., -53.), 8.6, 7.1));
    width = min(width, scrambleDistance(p, vec2(-.8, 3.), vec2(-12., 39.), 11.8, 5.7));
    width = min(width, scrambleDistance(p, vec2(-3., 3.), vec2(-18., -12.), 11.4, 3.35));
    width = min(width, scrambleDistance(p, vec2(-18., -12.), vec2(-43., -41.), 3.4, 2.1));
    width = min(width, scrambleDistance(p, vec2(-14.6, .6), vec2(-6., 12.4), 7., 8.));
    width = min(width, scrambleDistance(p, vec2(8., 2.), vec2(11., 10.), 8., 6.5));
    if (lane.edge > 4.) lane.edge = 4.5;
    lane.edge = mix(lane.edge, clamp(width, -15., 2.44), scale);
    if (scale > .95) {
        lane.radius = 8.;
        lane.across = p.y - .124 * p.x;
        lane.along = p.x + .124 * p.y;
        lane.style = 0u;
    }
    stripes = scrambleWalk(p, vec2(2.68, 3.62), vec2(.561, .828), vec2(15.39, 5.18), aa);
    stripes = max(stripes, scrambleWalk(p, vec2(9.68,-14.55), vec2(.982,.189), vec2(7.92,4.68), aa));
    stripes = max(stripes, scrambleWalk(p, vec2(21.85,6.08),vec2(-.132,.991),vec2(8.86,3.28),aa));
    stripes = max(stripes, scrambleWalk(p, vec2(-26.77,-1.9), vec2(-.169,.986),vec2(6.97,3.22),aa));
    stripes = max(stripes, scrambleWalk(p, vec2(-7.6,20.33),vec2(.982,.189),vec2(7.43,2.95),aa));
    // White bars set back from the pedestrian paths, for left-hand traffic.
    vec2 west = vec2(p.x + .132 * p.y, p.y - .132 * p.x);
    vec2 north = vec2(p.y - .25 * p.x, p.x + .25 * p.y);
    float stops = paintStrip(west.x + 31.04,.16,aa) * paintStrip(west.y + .91,3.05,aa);
    stops = max(stops,paintStrip(west.x - 26.89,.16,aa) * paintStrip(west.y - 4.41,3.01,aa));
    stops = max(stops,paintStrip(north.x + 23.19,.16,aa) * paintStrip(north.y - 10.62,3.17,aa));
    vec2 south = vec2(-.776 * p.y + .63 * p.x, .63 * p.y + .776 * p.x);
    stops = max(stops,paintStrip(south.x + 31.32,.16,aa) * paintStrip(south.y - 5.41,2.76,aa));
    stripes.x = max(stripes.x, stops * scale);
}

vec3 scrambleAsphalt(vec3 base, vec2 p, float aa, float grit) {
    // Recessed cast-iron utility covers between the crossings.
    vec2 a = p - vec2(-12.55, -4.12);
    vec2 b = p - vec2(5.61, 10.77);
    vec2 q = dot(a,a) < dot(b,b) ? a : b;
    float r = length(q);
    if (r < .54 && aa < .23) {
        float rim = paintStrip(r - .341,.028,aa);
        float face = paintStrip(r,.292,aa);
        float knurl = max(repeatingJoint(q.x + q.y,.062,.009,aa),
                          repeatingJoint(q.y - q.x,.062,.009,aa));
        float ridges = repeatingJoint(r,.11,.014,aa);
        float lift = (.68 + .29 * knurl + .19 * ridges + .34 * grit);
        vec3 iron = vec3(.078, .069, .057) * lift;
        base = mix(base, iron * .38, paintStrip(r,.373,aa));
        base = mix(base, iron * 1.67, rim);
        base = mix(base, iron, face);
    }
    return base;
}
#endif
