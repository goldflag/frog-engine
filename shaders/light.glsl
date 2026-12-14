#ifndef FROG_LIGHT
#define FROG_LIGHT
#include "district.glsl"
layout(set = 0, binding = 18) uniform sampler2DShadow shadowMap;
float filteredVisibility(vec2 uv, float y, float bias) {
    vec3 q = vec3(uv / 3072., shadowDepth(y + bias));
    // A rotated tent over four hardware-filtered comparisons.
    vec2 d = vec2(.65, .22) / 3072.;
    float a = textureLod(shadowMap, q + vec3(d, 0.), 0.);
    float b = textureLod(shadowMap, q - vec3(d, 0.), 0.);
    float c = textureLod(shadowMap, q + vec3(-d.y, d.x, 0.), 0.);
    float e = textureLod(shadowMap, q + vec3(d.y, -d.x, 0.), 0.);
    return (a + b + c + e) * .25;
}
// The chart stores height, measured along the light. Reconstruct the
// receiver's height on each side of the filter instead of using a single
// large offset at oblique incidence. Keep half a D16 step of clearance.
float localVisibility(vec2 uv, float y, vec3 n) {
    vec3 sun = beamDirection();
    float incidence = dot(n,sun);
    float pitch = 1. / (16384. * frame.shadow.z);
    vec2 slope = -n.xz * sun.y * sign(incidence) / max(.21, abs(incidence));
    float bias = .043 + pitch * (.14 + .84*length(slope));
    vec3 p = vec3(uv / 3072., shadowDepth(y + bias));
    // Two comparisons along the ray separate close, sharp contacts from
    // shadows cast across a street or down from the top of a tall tower.
    float high = 1. - textureLod(shadowMap, vec3(p.xy, shadowDepth(y + 34.*sun.y)), 0.);
    float tall = 1. - textureLod(shadowMap, vec3(p.xy, shadowDepth(y + 91.*sun.y)), 0.);
    float width = .67 + .12*(1.-abs(incidence)) + .39*high + .71*tall;
    vec2 a = vec2(.94, .34) * width, b = vec2(-a.y, a.x);
    vec2 axis = sun.xz / max(.35,sun.y);
    a += axis * (.094*high*dot(a,axis));
    b += axis * (.094*high*dot(b,axis));
    float unit = shadowDepth(y + pitch) - shadowDepth(y);
    vec3 du = vec3(a / 3072., dot(a,slope)*unit);
    vec3 dv = vec3(b / 3072., dot(b,slope)*unit);
    return .25 * (textureLod(shadowMap,p+du,0.) + textureLod(shadowMap,p-du,0.) +
                  textureLod(shadowMap,p+dv,0.) + textureLod(shadowMap,p-dv,0.));
}
float visibility(vec3 p, vec3 n) {
    if (frame.shadow.w == 0.)
        return 1.;
    vec2 offset = lightOffset(p);
    float extent = min(1., frame.shadow.w);
    float blend = 1. - smoothstep(.405, .493, max(abs(offset.x),abs(offset.y)) / extent);
    if (blend <= 0.)
        return 1.;
    float bias = (.34 + 1.05 * (1. - abs(dot(beamDirection(), n)))) / frame.shadow.z;
    float district = 3072.;
    float focus = 0.;
    float local = 0.;
    if (frame.shadow.w > 1.) {
        // Coordinates match the snapped, magnified viewport in gpu_district.cpp.
        district = 2048.;
        vec2 q = offset * 16384. + roundEven(frame.forwardTime.xz * 4096.);
        focus = (frame.shadow.w - 1.) * (1. - smoothstep(396., 507., max(abs(q.x), abs(q.y))));
        if (focus > 0.)
            local = localVisibility(q + vec2(2560.,512.), p.y, n);
        if (focus >= 1.)
            return local;
    }
    float far = filteredVisibility((offset + .5) * district, p.y, bias / district);
    return mix(mix(1., far, blend), local, focus);
}
#endif
