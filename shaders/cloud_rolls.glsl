#ifndef FROG_CLOUD_ROLLS
#define FROG_CLOUD_ROLLS
#include "frame.glsl"

// Horizontal convective rolls organise shallow cumulus into streets.
// Choose adjacent bearings on a periodic chart, so turning the wind
// crossfades two stationary patterns instead of rotating the sky about
// the camera. One longitudinal revolution is exactly 8192 tiles.
struct CloudRolls {
    vec4 first;
    vec4 second;
    vec2 gain;
};
vec4 rollWave(mat3 axes, vec2 travel, float sector) {
    float a = sector * (PI / 12.);
    vec2 k = round((8192./17.)*vec2(-sin(a),cos(a))) / 8192.;
    vec2 slope = k / (4891.97 * max(.25,frame.globe.x));
    float origin = fract(dot(frame.mercator.xy,k)) + dot(frame.mercator.zw,k);
    return vec4(axes*vec3(slope.x,0.,slope.y),fract(origin-dot(travel,slope)));
}
CloudRolls cloudRolls(mat3 axes, vec2 travel, float sheet, float deep) {
    float speed = length(frame.wind.xy);
    float strength = smoothstep(2.,11.,speed) * smoothstep(.25,.52,frame.globe.x);
    strength *= (1.-sheet)*(1.-deep);
    if (strength <= 0.)
        return CloudRolls(vec4(0.),vec4(0.),vec2(0.));
    float bearing = atan(frame.wind.y,frame.wind.x)*(12./PI);
    float t = smoothstep(.19,.81,fract(bearing));
    return CloudRolls(rollWave(axes,travel,floor(bearing)),
                      rollWave(axes,travel,floor(bearing)+1.),strength*vec2(1.-t,t));
}
float rollLift(CloudRolls rolls, vec3 delta, vec4 region, vec4 weather) {
    if (rolls.gain.x + rolls.gain.y <= 0.)
        return 0.;
    vec4 p = vec4(delta,1.);
    vec2 crosswind = vec2(dot(p,rolls.first),dot(p,rolls.second));
    // The rolls occur in patches. Variations in humidity change their
    // strength and bend the axis. Mixing unequal spacings lets a train
    // of thermals merge or dissipate before it crosses the next one.
    float bend = .94*(region.r-.5) + .29*(weather.a-.5) + .44*(region.g-.47);
    float front = .81*(region.a-.5) - .41*(weather.r-.5) + .73*(region.g-.47);
    vec2 wave = .54*cos(TAU*(17.*crosswind+bend)) + .38*cos(TAU*(11.*crosswind+front))
              + .29*cos(TAU*(23.*crosswind-.63*front+.45*bend));
    float strength = smoothstep(.365,.696,.64*region.a+.36*weather.r);
    return (.014+.093*strength) * dot(wave,rolls.gain);
}
#endif
