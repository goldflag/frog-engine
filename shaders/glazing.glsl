#ifndef FROG_GLAZING
#define FROG_GLAZING
#include "skyline.glsl"

layout(set = 0, binding = 25) uniform texture2D skyline;
uint silhouette(vec2 coordinate) {
    vec2 q = (coordinate - vec2(2700., 400.)) * (2. / 3.) + 2048.;
    if (min(q.x, q.y) < 0. || max(q.x, q.y) >= 4096.)
        return 0u;
    return uint(texelFetch(sampler2D(skyline, bayLinear), ivec2(q), 0).r * 65535. + .5);
}
// A view-independent 1.5 m skyline field also includes what is behind the
// eye. Ray marching is confined to nearby panes, with analytic sky above.
vec3 reflectedGlazing(vec3 position, vec3 r, vec3 n, float solar, float range, float texel,
                      float agl, bool windscreen) {
    vec3 sky = skyAt(solar);
    float day = smoothstep(-.155,.29,solar);
    float low = smoothstep(-.048,.31,r.y);
    float cover = weatherVisibility() * smoothstep(.27,.91,frame.weather.x);
    float height = clamp(position.y,.0,560.);
    float skyline = smoothstep(18.,238.,height);
    // The lower half of a pane usually sees masonry, trees and roads.
    // Unresolved blocks should reflect their darker surroundings even
    // when the individual reflected buildings are too small to trace.
    vec3 street = mix(vec3(.0016,.0025,.0046),vec3(.037,.039,.041),day);
    street *= (.75+.65*skyline) * (1.-.43*cover);
    float skyWeight = mix(low,smoothstep(-.015,.105,r.y),skyline);
    vec3 c = street;
    if (skyWeight>.001) {
        float rough = clamp(.014+.008*texel,.014,.114);
        vec3 vault = sky;
        if (frame.eye.y < skyCeilingMetres)
            vault = skyReflection(r,rough,2.).rgb;
        if (weatherVisibility()>.0 && frame.weather.x>.0) {
            vec3 shift = relativePoint(position);
            float base = frame.weather.y + .24*frame.weather.z;
            float lengthM = max(1.,base-height)/max(.04,r.y);
            vec3 incident = normalize(vec3(shift.x,height,shift.z)+r*lengthM);
            vec4 cloud = skyReflection(incident,rough,1.)*weatherVisibility();
            vec3 grey = surfaceSky(height) * vec3(1.00,.91,.81);
            vault = mix(vault,grey,cover*(1.-smoothstep(.0,.15,r.y)));
            vault = vault*(1.-cloud.a)+cloud.rgb;
        }
        vault = reflectedFog(vault,r,marineDepth(relativePoint(position).xz,height));
        c = mix(street,vault,skyWeight);
    }
    float strength=1.-smoothstep(250.,1110.,range);
    if(strength<=0. || r.y>.95 || (abs(n.y)>.55 && !windscreen))return c;
    if(frame.site.w==4.){
        vec2 offset=(position.xz-frame.site.xy+n.xz*(mapPitch()*.72))/vec2(frame.site.z,6371000.);
        return reflectedBlock(c,mercatorOffset(offset)*2.,max(.03,agl),r,texel,strength);
    }
    if(frame.site.w!=1.)return c;
    vec3 start = position + n * 1.6;
    float t = 2., last = 0.;
    for (int i = 0; i < 13; i++) {
        vec3 p = start + r * t;
        if (p.y < 0. || p.y > 339.)
            break;
        uint s = silhouette(p.xz);
        float height = .5 * float(s >> 6);
        if (height >= p.y && s != 0u) {
            for (int j = 0; j < 3; j++) {
                float mid = (last + t) * .5;
                vec3 pt = start + r * mid;
                uint probe = silhouette(pt.xz);
                if (.5 * float(probe >> 6) > pt.y) {
                    t = mid;
                    s = probe;
                } else
                    last = mid;
            }
            p = start + r * t;
            float signature = float(s & 63u);
            float floorY = p.y * (.232 + .048 * fract(.73 * signature));
            float windowX = (p.x + p.z) * .31;
            float detail = 1. - smoothstep(.09, .65, texel + t * .002);
            float pane = step(.24, fract(floorY)) * step(.21, fract(windowX));
            float tint = fract(signature * .613);
            float variation = hash12(floor(vec2(windowX, floorY)));
            float shade = mix(.65, 1. - pane * (.63 - .28 * variation), detail);
            vec3 body = mix(vec3(.055, .077, .093), vec3(.352, .312, .278), tint);
            float ambient = .28 + .72 * smoothstep(0., height, p.y);
            vec3 reflectance = body * (sky * 1.56 + vec3(day * .40)) * ambient * shade;
            reflectance += vec3(.295, .2, .109) * (1. - day) * detail * pane * step(.64, variation);
            return mix(c, reflectance, strength * (1. - smoothstep(170., 420., t)));
        }
        last = t;
        t = t * 1.37 + 3.6;
    }
    return c;
}
#endif
