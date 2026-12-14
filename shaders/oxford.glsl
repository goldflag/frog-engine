#ifndef FROG_OXFORD
#define FROG_OXFORD
#include "road_tools.glsl"
#include "shop_font.glsl"

// Two short stencils in the existing distance-field typeface. p.x points
// to the reader's right, p.y towards their feet. Keep the arrow separate
// so it survives a chip in a letter or a steep perspective.
float londonWarning(vec2 p, float pixel, bool left) {
    if (pixel > .113 || abs(p.y) > .23 || abs(p.x) > 1.35)
        return 0.;
    float direction = left ? -1. : 1.;
    vec2 a = vec2(p.x * direction - 1.04, p.y);
    float stem = roadBand(a.x, .181, pixel) * roadBand(a.y, .025, pixel);
    float tip = roadBand(abs(a.y) + a.x - .187, .031, pixel * 1.39) * roadBand(a.x - .118, .088, pixel);
    float arrow = max(stem, tip);
    // LOOK LEFT or LOOK RIGHT, little-endian ASCII
    uvec3 word = left ? uvec3(0x4b4f4f4cu, 0x46454c20u, 0x54u) : uvec3(0x4b4f4f4cu, 0x47495220u, 0x5448u);
    float count = left ? 9. : 10.;
    float u = (p.x + .211 * direction) / .195 + .5 * count;
    if (u < 0. || u >= count)
        return arrow;
    uint i = uint(u);
    uint c = (word[i / 4u] >> (8u * (i % 4u))) & 255u;
    if (c == 32u)
        return arrow;
    uint cell = c - 32u;
    vec2 start = 64. * vec2(cell % 16u, cell / 16u);
    vec2 point = start + vec2(c == 73u ? 15. : 23., 29.) + vec2(fract(u) - .5, p.y / .386) * 39.;
    float glyph = textureLod(shopFont, point / vec2(1024., 512.), 0.).r;
    float aa = clamp(1.55 * pixel / .195, .039, .49);
    return max(arrow, smoothstep(.46 - aa, .46 + aa, glyph) * (1. - smoothstep(.045, .113, pixel)));
}

// Local basis from the four mapped corner nodes. X runs toward the east
// along pedestrianised Oxford Street, Y south along Regent Street. This
// changes only the ground finish. The existing traffic, signal and walker
// networks remain the sole source of motion here.
vec2 oxfordOffset(vec2 mt) {
    precise vec2 tile = vec2(8185., 5447.) - 2. * frame.mercator.xy;
    precise vec2 p = (mt - tile - vec2(.536987305, .522827148)) * 1520.43758;
    vec2 east = vec2(.980580676, -.196116135);
    return vec2(dot(east, p), dot(vec2(-east.y, east.x), p));
}
float oxfordPlaza(vec2 p) {
    vec2 edge = vec2(1.) - smoothstep(vec2(24., 10.4), vec2(42., 14.6), abs(p));
    return edge.x * edge.y;
}

// The pedestrianised arms retain their old asphalt, granite channels
// and traces of lane paint in the first phase of the conversion.
vec3 oxfordApproach(vec3 paving, vec2 p, vec2 mt, vec2 aa, float footprint, float wet) {
    vec2 q = abs(p);
    float edge = q.y - 6.83;
    float coverage = smoothstep(16.34, 16.82, length(p)) * (1. - smoothstep(34., 43., q.x));
    if (coverage <= 0. || edge > .37 + aa.y)
        return paving;
    float small = 1. - smoothstep(.056, .39, footprint);
    float grain = textureLod(rockMap, fract(mt) * 476., max(0., log2(max(.001, footprint) * 124.))).g - .5;
    float value = .94 + .51 * grain;
    if (small > 0. && hasScans()) {
        SurfaceScan scan = detailScan(asphaltScan, fract(mt) * 727., footprint * .5);
        value *= mix(1., clamp(scan.color.g, .33, 2.), .60 * small);
    }
    vec3 asphalt = vec3(.106, .101, .098) * value;
    float old = roadBand(p.y, .059, aa.y) * roadJoint(p.x, 7., 1.34, aa.x);
    float white = roadBand(edge + .30, .059, aa.y);
    float erosion = clamp(value - .74, .13, .58) * smoothstep(12.6, 17.8, q.x);
    asphalt = mix(asphalt, vec3(.48, .45, .42), max(old, white) * erosion);
    float lip = roadBand(edge - .079, .085, aa.y);
    float joint = roadJoint(p.x, 1.17, .009, aa.x);
    asphalt = mix(asphalt, vec3(.231, .217, .198) * value * (1. - .62 * joint), lip);
    coverage *= 1. - smoothstep(.16 - aa.y, .16 + aa.y, edge);
    return mix(paving, asphalt * (1. - .37 * wet), coverage);
}

vec3 oxfordCrossing(vec3 base, vec2 p, vec2 aa, float wear) {
    // Light buff disc, dark inlaid dividers and white studs. Distance
    // to a union keeps the forward and diagonal walks open at the joins.
    float w = max(.002, max(aa.x, aa.y));
    vec2 q = abs(p);
    float disc = 1. - smoothstep(16.6 - w, 16.6 + w, length(p));
    float across = abs(q.y - 11.65) - 2.68;
    float diagonal = abs(q.x - q.y) * .707107 - 2.18;
    float side = q.x - 8.63;
    float inner = min(across, diagonal);
    float edge = min(inner, max(-side, q.y - 9.01));
    float along = edge < inner ? q.y : diagonal < across ? (q.x + q.y) * .707107 : p.x;
    float rim = roadBand(edge, .094, w) * disc;
    float stud = roadBand(edge, .056, w) * roadJoint(along, .71, .06, w) * disc;
    float bar = roadBand(q.y - 16.96, .151, aa.y) * roadBand(q.x - 5., 4.76, aa.x);
    bar *= 1. - smoothstep(-w, w, p.x * sign(p.y));
    float label = londonWarning(vec2(-sign(p.x) * (q.y - 11.65) * sign(p.y), q.x - 9.35), w, false);
    float variation = clamp(1. + .37 * wear, .67, 1.24);
    vec3 buff = vec3(.216, .194, .172) * variation;
    base = mix(base, buff, disc);
    base = mix(base, vec3(.041, .043, .046) * variation, rim);
    float white = max(stud, max(bar, label * disc));
    return mix(base, vec3(.67, .65, .60), white * clamp(.82 + .71 * wear, .22, .99));
}
#endif
