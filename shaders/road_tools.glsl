#ifndef FROG_ROAD_TOOLS
#define FROG_ROAD_TOOLS
// Distances and half filter extents are metres. Convolve thin paint and
// joints separately along and across a street. At a grazing angle one axis
// of a pixel can cover several metres while the other still resolves a seam.
float roadAA(vec2 axis, vec2 dx, vec2 dy) {
    return max(.0013, .5 * (abs(dot(dx, axis)) + abs(dot(dy, axis))));
}
float roadBand(float p, float radius, float aa) {
    return clamp(.5 + .5 * (radius - abs(p)) / aa, 0., min(1., radius / aa));
}
float roadCycle(float p, float period) {
    return (fract(p / period + .5) - .5) * period;
}
float roadJoint(float p, float period, float radius, float aa) {
    return mix(roadBand(roadCycle(p, period), radius, aa), 2. * radius / period,
               smoothstep(.17, .49, aa / period));
}
float roadBox(vec2 q, vec2 size, vec2 aa) {
    return roadBand(q.x, size.x, aa.x) * roadBand(q.y, size.y, aa.y);
}

// Cast iron cover, tarred annulus, cast ribs and two pick holes. Place
// features along an actual line, keeping the entire disk off the paint.
vec3 roadCover(vec3 base, vec2 q, vec2 aa, float wear, inout float iron) {
    float r = length(q);
    float w = max(.0015, dot(aa, abs(q)) / max(.01, r));
    float ring = roadBand(r - .39, .052, w);
    float lid = roadBand(r, .36, w);
    float rim = roadBand(r - .348, .014, w) + roadBand(r - .262, .009, w);
    float lip = roadBand(r - .331, .005, w) + roadBand(r - .247, .005, w);
    float cells = max(roadJoint(q.x, .052, .005, aa.x), roadJoint(q.y, .052, .005, aa.y));
    float holes = roadBand(length(vec2(q.x, abs(q.y) - .223)), .017, max(aa.x, aa.y));
    float height = .81 + .28 * cells - .54 * rim + .74 * lip - .71 * holes + .29 * wear;
    iron = max(iron, lid);
    return mix(base * (1. - .52 * ring), vec3(.058, .049, .041) * max(.10, height), lid);
}

// Rectangular storm inlet in the concrete gutter. The longer bars sit
// perpendicular to the curb. Anti-alias the slots before blending the frame.
vec3 roadDrain(vec3 base, vec2 q, vec2 aa, float wear, inout float iron) {
    float surround = roadBox(q, vec2(.247, .442), aa);
    float rim = roadBox(q, vec2(.220, .408), aa);
    float open = roadBox(q, vec2(.19, .371), aa);
    float ribs = max(roadJoint(q.y, .065, .011, aa.y), roadBand(q.x, .014, aa.x));
    float shine = roadJoint(q.y - .009, .065, .003, aa.y);
    vec3 metal = vec3(.058, .052, .043) * (1. + wear * .28);
    vec3 grate = mix(metal, vec3(.005, .004, .003) + metal * (ribs + shine * .72), open);
    iron = max(iron, rim);
    return mix(base * (1. - surround * .60), grate, rim);
}

#endif
