#ifndef FROG_AERIAL_GRID
#define FROG_AERIAL_GRID

// Sixteen knots in optical depth. Pack pairs into four quadrants of
// each of the two scratch layers left over from cloud reconstruction.
const int airKnots = 16;
ivec3 airTile(int knot) {
    return ivec3((knot >> 1) & 1, (knot >> 2) & 1, 2 + (knot >> 3));
}
vec2 airJitter() {
    return frame.sampleInfo.xy * 3.2;
}
// Share the height and water content of the inversion between the
// viewing ray, receivers in shadow and the reflected hemisphere.
vec2 marineProfile(vec3 ground, out vec4 roll) {
    vec4 air = vapor(ground);
    roll = vapor(ground.yzx*4. + .24*(air.arg-.5));
    float wet = smoothstep(.24,.70,.47*air.r + .18*air.a + .35*roll.r);
    float level = 13. + 97.*wet + 61.*(roll.a-.5) + 39.*(roll.g-.47);
    return vec2(level,.13 + 1.44*wet);
}
float marineExtinction() {
    return .00392 * frame.weather.w * marineLayer() * frame.stream.w * weatherRange();
}
float shaftWeight() {
    float sun = smoothstep(.0,.084,frame.sun.y)*(1.-smoothstep(.55,.81,frame.sun.y));
    float cover = smoothstep(.12,.35,frame.weather.x)*(1.-smoothstep(.69,.93,frame.weather.x));
    return sun*cover;
}
float airWeight() {
    float low = 1.-smoothstep(7200.,14500.,frame.eye.y);
    float dry = 1.-smoothstep(.27,.45,frame.weather.w);
    return max(shaftWeight(),smoothstep(0.,.31,weatherRain()))*low*dry;
}
vec2 airPath(vec3 ray) {
    // The distribution depends only on the layer, never on which
    // receiver happens to be visible. Increasing spacing near the horizon
    // preserves the first few hundred metres even on long grazing rays.
    bool fog = marineLayer() > 0.;
    float top = fog ? 232. : frame.weather.y + .062*frame.weather.z;
    vec2 chord = layerChord(ray.y, fog ? 112000. : 26800., vec2(-3.,top));
    return vec2(chord.x, log2(1. + max(0.,chord.y - chord.x) / 324.));
}
#endif
