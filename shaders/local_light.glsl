#ifndef FROG_LOCAL_LIGHT
#define FROG_LOCAL_LIGHT

// The temporal scene is RGBA16F. Keep background (0), ordinary untagged
// materials (1), road (>1) and glass (<0) intact. [.5,1) has 1024 distinct
// values, enough for two five-bit estimates. Use .25 for water and lamps.
const float skipLocalLight = .25;
float surfaceWeight(float tag) {
    return tag >= .25 && tag < .5 ? (tag - .25) * 4. : 1.;
}
float localY(vec3 light) {
    return dot(light, vec3(.2126, .7152, .0722));
}
float diffuseHint(vec3 albedo, vec3 sun, vec3 outgoing) {
    float direct = localY(sun) / max(.00001, localY(outgoing));
    float pigment = sqrt(max(0., localY(albedo)));
    vec2 q = round(clamp(vec2(direct, pigment), 0., 1.) * 31.);
    return .5 + dot(q, vec2(1., 32.)) / 2048.;
}
vec2 diffuseTerms(float hint) {
    uint q = uint((hint - .5) * 2048.);
    float pigment = float(q >> 5u) / 31.;
    return vec2(float(q & 31u) / 31., pigment * pigment);
}
#endif
