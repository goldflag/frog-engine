#version 450
#extension GL_GOOGLE_include_directive : require
#include "wave_mask.glsl"

layout(location=0) out vec2 local;
layout(location=1) flat out vec4 sprayData;
layout(location=2) flat out vec3 center;

uint mixBits(uint x) {
    x = (x ^ (x >> 16u)) * 0x7feb352du;
    x = (x ^ (x >> 15u)) * 0x846ca68bu;
    return x ^ (x >> 16u);
}
float uniform01(uint h) {
    return float(h & 0xffffffu) * (1. / 16777216.);
}

void main() {
    gl_Position = vec4(0.,0.,-1.,1.);
    uint id = uint(gl_InstanceIndex);
    bool distant = id >= 16384u;
    int side = distant ? 512 : 2048;
    ivec2 cell = ivec2(id & 127u, (id >> 7u) & 127u) - 64;
    ivec2 fixedCell = ivec2(floor(frame.mercator.zw * float(side))) + cell;
    uvec2 wrapped = uvec2(fixedCell) & uint(side-1);
    uint seed = mixBits(wrapped.x + 2048u * wrapped.y + (distant ? 135013u : 1u));
    float variation = uniform01(seed);
    float gust = uniform01(mixBits(seed + 439u));
    vec2 random = vec2(uniform01(mixBits(seed + 17u)), uniform01(mixBits(seed + 37u)));
    vec2 mt = (vec2(fixedCell) + random) / float(side);
    // Use local Mercator differences to retain centimetre precision.
    float span = seaPeriods().x * oceanRepeats.x;
    float spacing = span / float(side);
    vec2 origin = (mt - frame.mercator.zw) * span;
    float range = length(vec3(origin, frame.eye.y));
    float visibility = 1. - smoothstep(41., 61., range / spacing);
    if (distant)
        visibility *= smoothstep(10.25,15.25,range / spacing);
    visibility *= smoothstep(2., 8., range) * (1. - smoothstep(300.,420.,frame.eye.y));
    if (visibility < .001)
        return;
    vec4 clip = frame.viewProj * vec4(origin.x,-frame.eye.y,origin.y,1.);
    if (clip.w < -24. || any(greaterThan(abs(clip.xy),vec2(clip.w+52.))))
        return;

    float speed = length(frame.wind.xy);
    float gale = smoothstep(10.,23.,speed);
    float life = (.64 + .66 * gust) * (.66 + .34 * gale);
    float progress = fract(variation + frame.wind.w / life);
    float age = progress * life;
    // Follow the local wave packet over the lifetime of a spray filament.
    // Estimate the launch height from its advected phase so a random access
    // frame does not need the ocean texture from a previous frame.
    vec2 advect = frame.wind.xy * age;
    vec2 crestUV = mt + advect * (.56 / span);
    vec4 longBand = longWaves(crestUV, waveBandsCount);
    vec4 disp = longWaves(crestUV, 0);
    float convergence = longBand.z + .064*disp.x + .54*longBand.w;
    float activeWave = smoothstep(.205 + .065 * (1.-gale), .475, convergence) * gale;
    vec2 angle = angularDelta(groundNormal(origin));
    if (activeWave < .004) {
        vec2 at = bayPosition(angle);
        if (bayWeight(at) <= .0 || !hasCoast())
            return;
        vec3 shore = shoreAt(at);
        if (shore.x < 1. || surfZone(shore) < .01)
            return;
    }
    vec2 chart = chartLocation(angle);
    float h = terrainHeight(origin,angle,chart);
    if (h > .53 || alpsWeight(chart) > 0.)
        return;
    vec2 shoal;
    vec3 wave = waveMask(angle, mt, h, shoal);
    float crest = activeWave*smoothstep(.15, .98, wave.x);
    visibility *= max(crest,shoal.y*(.36+.64*gale));
    if (visibility < .001)
        return;

    vec2 downwind = frame.wind.xy / max(.1,speed);
    vec2 crossWind = vec2(-downwind.y,downwind.x);
    vec2 xz = origin + disp.yz * wave.x + advect * (.38 + .22*random.x + .17*progress);
    xz += (.5 - random.y) * crossWind * age * 1.61;
    float loft = 4.905 * age * (life - age);
    float y = h + shoal.x + disp.x * wave.x + loft - .5 * frame.world.y * dot(xz,xz);
    center = vec3(xz.x, y-frame.eye.y, xz.y);
    float alpha = smoothstep(0.,.16,progress) * (1.-smoothstep(.37,1.,progress));
    alpha *= visibility;
    // Project the long wind-stretched axis of a tuft of droplets. The
    // round core remains visible when looking straight along the wind.
    vec3 axis = vec3(downwind.x,.50-.82*progress,downwind.y);
    vec2 direction = vec2(dot(frame.rightTan.xyz,axis),dot(frame.upTan.xyz,axis));
    float run = length(direction);
    vec2 a = run > .001 ? direction/run : vec2(1.,0.);
    vec2 b = vec2(-a.y,a.x);
    float radius = (.30 + .33*random.x + .32*progress) * (distant ? 2.38 : 1.);
    float stretch = sqrt(1. + run*run*(2.14 + 13.5*progress));
    const vec2 corners[] = vec2[](vec2(-1,-1),vec2(1,-1),vec2(1,1),
                                  vec2(-1,-1),vec2(1,1),vec2(-1,1));
    local = corners[gl_VertexIndex];
    vec2 offset = (a * (local.x * stretch) + b * local.y) * radius * 1.87;
    vec3 point = center + frame.rightTan.xyz * offset.x + frame.upTan.xyz * offset.y;
    gl_Position = frame.viewProj * vec4(point,1.);
    sprayData = vec4(alpha * (distant ? .57 : .73),variation,gust,progress);
}
