#ifndef FROG_PHENOLOGY
#define FROG_PHENOLOGY
#include "frame.glsl"

// Work in days since a northern January. Roll over in February so the
// last subtropical leaves can fall across New Year. Avoid inferring
// winter from cloud, rain or snow, which can change in a few seconds.
struct GrowingSeason {
    float day;
    float bud;
    float peak;
    float deciduous;
};

GrowingSeason growingSeason(float elevation, vec2 delta) {
    float latitude = (.5 - frame.globe.w) * 180. - degrees(delta.y);
    float day = frame.season.x + (latitude < 0. ? 182.625 : 0.);
    day = mod(day - 32., 365.25) + 32.;
    float lat = abs(latitude);
    float lon = (frame.globe.z - .5) * 360. + degrees(delta.x);
    float height = max(0., elevation - 140.);
    // Mild maritime lowlands have a longer growing season than
    // inland uplands. The gradients approximate regional climate.
    float mild = (1. - smoothstep(4., 26., abs(lon + 2.))) * smoothstep(37., 49., lat);
    float pacific = 1. - smoothstep(1., 8., abs(lon + 123.));
    float japan = (1. - smoothstep(7., 22., abs(lon - 137.))) * (1. - smoothstep(35., 44., lat));
    vec3 coast = vec3(mild, pacific, japan) * (1. - smoothstep(0., 1100., height));
    if (latitude < 0.)
        coast = vec3(0.);
    float bud = 111. + 1.93 * (lat - 41.) + .018 * height - dot(coast, vec3(15., 24., 6.));
    float peak = 307. - 2.58 * (lat - 41.) - .017 * height + dot(coast, vec3(19., 8., 9.));
    float fraction = .965 * smoothstep(22., 39., lat + .006 * height) * smoothstep(12., 24., lat);
    fraction *= 1. - dot(coast, vec3(.025, .74, .11));
    return GrowingSeason(day, clamp(bud, 76., 172.), clamp(peak, 236., 335.), fraction);
}

// An undated flight always uses the original full-leaf crowns. Evergreen
// needles and palm fronds are identified by the tree records.
const vec4 fullLeaf = vec4(1., 0., 0., 0.);
vec4 leafStage(float elevation, vec2 delta, float height, bool street, float grove, vec3 variety) {
    GrowingSeason s = growingSeason(elevation, delta);
    if (variety.x > s.deciduous)
        return fullLeaf;
    // Neighbouring trees share a little of their timing, while early
    // and late varieties can be a month apart on the same street.
    float pause = 28. * (variety.y - .5) + 19. * (grove - .5);
    float spring = s.day - (s.bud + .55 * pause);
    float autumn = s.day - (s.peak + pause);
    float leaves = smoothstep(-16., 15., spring) * (1. - smoothstep(.0, 23., autumn));
    float young = 1. - smoothstep(8., 45., spring);
    float turn = smoothstep(-24., 2., autumn) + .40 * smoothstep(4., 20., autumn);
    // Shorter ornamental broadleaves can flower just before leaf-out.
    // Vectors do not identify species. Keep the effect local to urban
    // plantings, with a larger flowering fraction around central Japan.
    float flowers = .0;
    if (street && spring > -16. && spring < 9.) {
        vec2 city = vec2((frame.globe.z - .5) * 360., (.5 - frame.globe.w) * 180.) + degrees(delta * vec2(1., -1.));
        float japan = 1. - smoothstep(2., 9., length(city - vec2(138., 36.)));
        float planted = (.095 + .24 * japan) * (1. - smoothstep(12., 18., height));
        if (variety.x < planted) {
            flowers = smoothstep(-16., -5., spring) * (1. - smoothstep(-2., 9., spring));
            leaves = max(leaves, .71 * flowers);
        }
    }
    // Leaf density, colour stage, pigment variety. The vertex shader
    // fills w with the lowest live branch or the individual shoot key.
    return vec4(leaves, turn - young - flowers, .76 * variety.z + .24 * grove, 0.);
}
// Dormancy, recent leaf fall and fresh ground growth. Use the same
// low-frequency schedule on the mapped park surface and its near blades.
vec3 meadowStage(float elevation) {
    if (frame.season.y <= 0.)
        return vec3(0.);
    GrowingSeason s = growingSeason(elevation, vec2(0.));
    float spring = s.day - s.bud;
    float fall = s.day - s.peak;
    float sleeping = 1. - smoothstep(-46., 9., spring) * (1. - smoothstep(-17., 29., fall));
    float litter = smoothstep(-21., 18., fall) * (1. - smoothstep(22., 60., fall));
    litter += .24 * (1. - litter) * sleeping;
    float fresh = smoothstep(-26., 3., spring) * (1. - smoothstep(9., 54., spring));
    return vec3(sleeping, litter, fresh) * s.deciduous;
}

vec3 meadowPigment(vec3 color, vec3 stage, float wood) {
    // Preserve the variations of the underlying survey. Lawns retain
    // more green than the litter beneath a stand of deciduous trees.
    vec3 dry = mix(vec3(.16, -.19, .22), vec3(.28, -.27, .22), wood);
    vec3 fallen = mix(vec3(.08, -.047, -.08), vec3(.39, -.15, -.19), wood);
    return color * (1. + stage.x * dry + stage.y * fallen + stage.z * vec3(-.052, .08, .013));
}

vec3 seasonalTurf(vec3 color, float elevation, float wood) {
    return meadowPigment(color, meadowStage(elevation), wood);
}

// Horizontal offset of the trunk centre, in units of tree height. The
// same curve is projected into the shadow and the distant silhouette.
vec2 trunkBend(float height) {
    float t = max(0., height);
    float phase = 5.8 * t;
    return t * (vec2(cos(phase), sin(phase)) * .044 + vec2(.017, -.023));
}
#endif
