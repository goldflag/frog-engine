#ifndef FROG_NIGHT_SKY
#define FROG_NIGHT_SKY
#include "optics.glsl"

layout(binding = 54) uniform texture2D skyAtlas;

vec4 skyPage(vec2 uv) {
    uv.y = clamp(uv.y,.5/512.,1.-.5/512.);
    return textureLod(sampler2D(skyAtlas,repeatLinear),uv*vec2(1.,.5),0.);
}

// Bright stars occupy individual subtexel positions on the six faces.
// Project each point at the eye's angular resolution instead of magnifying
// a blurred raster through a long lens. The two-cell border is duplicated.
vec3 stars(vec3 direction, float pixel, float night) {
    vec3 a = abs(direction);
    bool x = a.x >= max(a.y,a.z);
    bool y = !x && a.y >= a.z;
    vec3 p = x ? direction.yzx : (y ? direction.zxy : direction);
    ivec2 offset = ivec2(x ? 0 : (y ? 256 : 512),p.z > 0. ? 512 : 768);
    vec2 projected = (p.xy / abs(p.z)) * 126. + 128.;
    ivec2 base = ivec2(floor(projected-.5));
    vec3 points = vec3(0.);
    p.z = abs(p.z);
    float scale = 1. / max(.00002,pixel);
    for (int i=0; i<4; ++i) {
        ivec2 cell = base + ivec2(i&1,i>>1);
        vec4 data = texelFetch(sampler2D(skyAtlas,repeatLinear),offset+cell,0);
        if (data.b <= 0.)
            continue;
        vec2 at = vec2(cell) + data.rg;
        vec3 v = normalize(vec3(at-128.,126.)) - p;
        float r2 = dot(v,v) * scale * scale;
        float core = exp(-r2 * (2.63 - 1.35*data.b));
        float halo = .065 * data.b * exp(-r2 * .44);
        float mass = (exp2(6.77 * data.b) - 1.) * .00924;
        vec3 tint = 1. + (data.a - .5) * vec3(-.92,.0,1.37);
        points += tint * mass * (core + halo);
    }
    // The unresolved stars retain the broad Milky Way and dark lanes.
    vec2 uv = vec2(.5-atan(direction.y,direction.x)/TAU,.5-asin(clamp(direction.z,-1.,1.))/PI);
    vec3 dust = skyPage(uv).rgb;
    return night * (points + night * dust * dust * .016);
}

vec3 moonDisk(vec3 ray,vec3 center,bool mapped) {
    // Impact parameter in lunar radii. Subtract nearly parallel vectors
    // before taking a length so a crescent remains smooth in a close view.
    vec3 b = (ray * dot(ray,center) - center) / frame.moon.w;
    float mu = sqrt(max(0.,1.-dot(b,b)));
    vec3 n = normalize(b-ray*mu);
    vec3 east = cross(frame.moonPole.xyz,frame.moonPrime.xyz);
    float u = atan(dot(n,east),dot(n,frame.moonPrime.xyz));
    float v = asin(clamp(dot(n,frame.moonPole.xyz),-1.,1.));
    vec2 uv = vec2(.5+u/TAU,.5-v/PI);
    float tone = mapped ? skyPage(uv).a : .742;
    float reflectance = pow(tone,2.2) * 1.94;

    float incidence = max(.0,dot(n,frame.sun.xyz));
    float rough = mix(incidence,2.*incidence/max(.001,incidence+mu),.84);
    float phase = frame.moonPrime.w;
    float phaseGain = frame.moonPole.w / max(.024,phase);
    float night = (1.-smoothstep(-.145,.02,frame.sun.y)) * (1.-smoothstep(42000.,195000.,frame.eye.y));
    float adaptation = .136 + 2.8 * night;
    float direct = rough * phaseGain;
    float earthshine = .003 * (1.-phase) * (1.-incidence);
    return reflectance * adaptation * (vec3(1.,.981,.937) * direct +
                                        vec3(.68,.86,1.) * earthshine);
}

vec3 celestialLight(vec3 ray, vec3 sun, float pixel) {
    bool mapped = textureSize(sampler2D(skyAtlas,repeatLinear),0).x > 1;
    float height = max(.0,frame.eye.y*.001);
    float dark = max(1. - smoothstep(-.19,-.05,frame.sun.y), smoothstep(45.,125.,height));
    vec3 source = sun;
    if (dark > 0. && mapped) {
        mat3 sky = mat3(frame.catalogEast.xyz,frame.catalogUp.xyz,frame.catalogSouth.xyz);
        float urban = height < 15. ? urbanEmission(ray,11800.,1.47) : 0.;
        float moon = frame.moonPole.w * smoothstep(-.025,.3,frame.moon.y);
        float adaptation = 1. - smoothstep(8.,62.,height);
        float visibility = dark / (1. + adaptation * (urban*6. + moon*1.75));
        source += stars(sky*ray,pixel,visibility);
    }
    vec3 center = apparentDirection(height,frame.moon.xyz);
    float angle = length(ray-center);
    // Compact aerosol aureole, resolved separately from the much wider
    // sky-view lobes. It travels through the same atmospheric column and
    // is occulted by the clouds and nearby silhouettes along this ray.
    if (frame.celestial.z > 0.) {
        float glare = .51 * exp(-angle * 10.) + 2.4 * exp(-angle * 36.);
        source += lunarFlux() * vec3(.91,1.24,1.76) * glare;
    }
    float edge = min(.0037,pixel*.68);
    if (angle < frame.moon.w + edge) {
        float cover = 1.-smoothstep(frame.moon.w-edge, frame.moon.w+edge,angle);
        source = mix(source,moonDisk(ray,center,mapped),cover);
    }
    return source;
}
#endif
