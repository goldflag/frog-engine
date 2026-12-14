#ifndef FROG_SHORELINE
#define FROG_SHORELINE
#include "district.glsl"

layout(set = 0, binding = 51) uniform texture2D coastalDepth;

bool hasCoast() {
    return textureSize(sampler2D(coastalDepth, bayLinear), 0).x > 1;
}

// Positive distance offshore, effective depth in metres, Pacific exposure.
// Some UNORM implementations round filtered bytes independently. A
// single count in the high byte moves a breaker by 4 m. Interpolate in
// float for the wave phase and wet edge, including across byte carries.
vec3 shoreAt(vec2 p) {
    vec2 grid = clamp(p / 12. + 1023.5, 0., 2047.);
    ivec2 cell = ivec2(min(grid, vec2(2046.)));
    vec2 f = grid - vec2(cell);
    vec4 a = texelFetch(sampler2D(coastalDepth, bayLinear), cell, 0);
    vec4 b = texelFetch(sampler2D(coastalDepth, bayLinear), cell + ivec2(1,0), 0);
    vec4 c = texelFetch(sampler2D(coastalDepth, bayLinear), cell + ivec2(0,1), 0);
    vec4 d = texelFetch(sampler2D(coastalDepth, bayLinear), cell + ivec2(1), 0);
    vec4 field = mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
    return vec3(dot(field.rg, vec2(1020., 255./64.)) - 128.,
                64. * field.b * field.b, field.a);
}

float waveShelter(float fallback, vec3 shore) {
    // Inside the Golden Gate a short wind chop remains even when swell
    // from the west is blocked. Keep the open reach in the narrows.
    float shortFetch = (1. - smoothstep(12., 184., shore.x)) * (1. - smoothstep(.03, .51, shore.z));
    float protection = (1. - smoothstep(.015, .84, shore.z)) * (.56 + .38 * shortFetch);
    return max(fallback * .92, protection);
}

float openBeach(vec2 p, vec3 shore) {
    // The broad sandy reach south of Seal Rocks. Keep the steeper
    // surveyed cliffs and the seawall at the eastern edge intact.
    return smoothstep(.31, .57, shore.z) * smoothstep(1650., 1860., p.y) *
           (1. - smoothstep(10700., 11200., p.y)) * (1. - smoothstep(-5900., -5300., p.x));
}

float swash(vec2 p) {
    // Long-period setup overlaid with the last broken wave.
    float t = frame.wind.w;
    float shear = .0131*p.y - .009*p.x;
    float pocket = .74*sin(.086*p.y + 2.78*cos(.021*p.y));
    return 5.7 + 3.71*sin(t*.116 + .38*sin(shear)) + 1.51*sin(t*.231 - shear) +
           2.73*sin(t*.652 + shear*.458 + .5*sin(.043*p.y) + pocket) +
           .88*sin(1.035*t-.043*p.y+.71*cos(.211*p.y));
}

float surfZone(vec3 shore) {
    return smoothstep(.18, .81, shore.z) * (1. - smoothstep(152., 354., shore.x)) *
           (1. - smoothstep(6., 16., shore.y));
}

float headlandWaves(vec2 p) {
    // North of Ocean Beach, the coast turns abruptly east. Incoming
    // waves pass *through* gaps in the offshore rocks. Only their
    // breaking and dissipation depend on the nearest outcrop.
    return 1. - smoothstep(1810.,2110.,p.y);
}

// Integrate 1/sqrt(g*h) along a mild beach profile. This slows the
// incoming crests continuously. Limit local surveyed depth variations
// to the refraction term so a dredged channel cannot reverse propagation.
struct Breaker {
    float height;
    float gradient;
    float cap;
    float wash;
};
Breaker breaker(vec2 p, vec3 shore) {
    float t = frame.wind.w;
    float d = max(0., shore.x);
    float cape = headlandWaves(p);
    float incoming = -7092. + .051 * (p.y-1960.) - p.x;
    float run = mix(d,incoming,cape);
    float depth = max(.10,max(shore.y,cape*min(5.9,.127*d+.21)));
    float c = sqrt(9.81 * (.56 + .029 * max(.0,run)));
    float tau = 2. * run / (c + 2.344);
    float along = .91 * p.y - .125 * p.x;
    float refract = clamp(.84 * (.029*run-depth), -3.1, 3.1) * (1.-.85*cape);
    float gale = smoothstep(6., 25., length(frame.wind.xy));
    float group = .67 + .22 * sin(.132*t + .0131*along + .079*tau) +
                  .11*cos(.089*t-.021*along+.14*tau);
    float time = t + tau + refract + 1.41*sin(.014*along + .076*tau)
               + .64*sin(.058*along - .021*run + .047*t)
               + .29*sin(.13*along + .028*run + .163*t)
               + .14*cos(.247*along + .21*t + .165*tau);
    vec3 k = vec3(.652, .531, .811);
    vec3 phase = k * time + vec3(.0091, -.0273, .0467)*along;
    vec3 cs=cos(phase), sn=sin(phase);
    vec3 weights=vec3(.57, .27, .16);
    float wave=dot(weights,cs);
    float slope=-dot(weights * k,sn) / c;
    float swell=(1.17+1.17*gale) * (.44+.89*group);
    float limit=.34*depth+.085;
    float amp=swell*limit / sqrt(swell*swell+limit*limit);
    float impact=cape*(1.-smoothstep(.0,28.,d));
    float backwash=sin(1.09*t-.28*d+.067*p.y+.57*cos(.54*t+.169*p.y));
    float h=amp*(wave+.49*wave*wave-.094+.38*impact*backwash);
    float intensity = (1.-smoothstep(.54,1.6,limit/swell));
    float bore = dot(weights, cos(phase - .48));
    float edge = smoothstep(.36, .81, wave + .32*bore);
    float foam = intensity * (.09*group + .48*edge + .52*smoothstep(.041,.77,bore));
    float thin = smoothstep(-7.,14.,shore.x) * (1. - smoothstep(14.,46.,d));
    foam += impact*(.063+.24*abs(backwash));
    return Breaker(h,amp*slope*(1.+.98*wave), foam,
                   thin * (.11 + .24*group + .08*wave));
}
#endif
