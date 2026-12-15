#ifndef FROG_AERIAL
#define FROG_AERIAL
#include "aerial_grid.glsl"

vec2 airKnot(int k, vec2 samplePx, vec2 size, vec2 extent) {
    if (k < 0)
        return vec2(0.);
    ivec3 tile = airTile(k);
    vec2 uv = (samplePx + vec2(tile.xy) * size) / extent;
    vec4 value = cloudFetch(uv, tile.z);
    return (k&1) == 0 ? value.xy : value.zw;
}

// Interpolate the integral up to the actual receiver. The road, bridge
// cables and the water between them share a ray but have different paths.
vec2 airColumn(vec3 ray, float limit) {
    vec2 path = airPath(ray);
    if (path.y <= 0. || limit <= path.x)
        return vec2(0.);
    float t = log2(1.+(limit-path.x)/324.) / path.y;
    float u = min(t,1.)*float(airKnots);
    int k = min(airKnots-1,int(u));
    vec2 extent = vec2(textureSize(sampler2DArray(cloudImage, repeatLinear), 0).xy);
    vec2 size = floor(.5*extent);
    vec2 uv = (gl_FragCoord.xy - frame.sampleInfo.xy + airJitter()) / frame.viewport.xy;
    vec2 p = clamp(uv * size, vec2(.5), size-.5);
    vec2 a = airKnot(k-1,p,size,extent);
    vec2 b = airKnot(k,p,size,extent);
    vec2 value = mix(a,b,u-float(k));
    if (marineLayer() <= 0.)
        return value;
    // Far along a grazing ray, the air between the eye and the bank
    // masks individual wisps and restores the colour of the horizon.
    float range = min(limit, path.x);
    float mist = smoothstep(11000.,81000.,range);
    float access = value.y / max(.0001,1.-exp(-value.x));
    return vec2(value.x * (1.-.88*mist),mix(access,.72,.86*mist));
}

// Correct only single scattering from the air between eye and receiver.
// Gaps contribute light even against dark ground. Shielded air loses
// the forward lobe, retaining diffuse illumination from the sky.
vec3 shafts(vec3 light, vec3 ray, vec2 column) {
    float weight = min(shaftWeight(),airWeight()) * weatherVisibility();
    if (weight <= 0. || column.x <= .0001)
        return light;
    float mu = dot(ray,frame.sun.xyz);
    float phase = min(3.8,.52*airPhase(mu).y + .094*max(0.,mu) + .026);
    float sunlit = column.y / column.x;
    float extinction = 1.-exp(-column.x*(aerosolLoss()+.011));
    vec3 direct = beamLight(.78) * (phase * extinction);
    // Limit the correction in luminance. A separate clamp on each
    // wavelength would paint a false coloured ring around an obscured sun.
    float available = max(.001,dot(light,photopic));
    float removed = 1.-exp(-dot(direct,photopic)/(.63*available));
    float shade = .63*(1.-sunlit)*removed;
    return light*(1.-weight*shade) + (weight*.66*sunlit)*direct;
}

// Scattering by illuminated raindrops around the antisolar direction.
// The single internal reflection has red on the outside. The weaker
// second reflection reverses the dispersion. Extend the broad tails
// away from the darker band between them.
vec3 rainbowPhase(vec3 ray) {
    float mu = -dot(ray,apparentSun(frame.eye.y*.001));
    if (mu < .51 || frame.sun.y <= 0.)
        return vec3(0.);
    float angle = degrees(acos(clamp(mu,.0,1.)));
    vec3 primary = vec3(42.31,41.48,40.64)-angle;
    vec3 outer = angle-vec3(50.6,52.1,53.6);
    vec3 first = smoothstep(vec3(-.62),vec3(.5),primary) *
                 (.067 + .933 * exp(-1.01*max(vec3(.0),primary)));
    vec3 second = smoothstep(vec3(-.72),vec3(.55),outer) * exp(-.72*max(vec3(.0),outer));
    return (.59*first+.098*second)*smoothstep(.51,.55,mu)*smoothstep(.0,.11,frame.sun.y);
}

vec3 fogLight(vec3 ray, float sunAccess) {
    float forward = max(0.,dot(ray,beamDirection()));
    float low = smoothstep(-.02,.31,beamDirection().y);
    vec3 sky = skyAt(frame.sun.y);
    vec3 diffuse = mix(sky,vec3(dot(sky,photopic)),.13);
    vec3 beam = beamLight(.125);
    float lobe = .26*pow(forward,5.) + .48*pow(forward,28.);
    float scatter = (.085+.127*low)*(.29+.71*sunAccess) + (.234+lobe)*sunAccess;
    return diffuse*vec3(.89,1.,1.09)*(.83+.45*sunAccess) + beam*scatter;
}

// A second ray leaves the receiver toward the sky. Approximate that
// short path by the vertical optical depth above the receiver. This
// keeps the bank anchored to the same terrain as the main volume.
float marineDepth(vec2 offset, float height) {
    float sigma = marineExtinction();
    if (sigma <= 0. || height >= 190.)
        return 0.;
    CloudField field = cloudField();
    float dip = .5*frame.world.y*dot(offset,offset);
    vec3 ground = field.origin + field.eastUpSouth*vec3(offset.x,-dip,offset.y);
    vec4 roll;
    vec2 profile = marineProfile(ground/8192.,roll);
    float depth = profile.x - max(.0,height);
    // Smooth the boundary over the unresolved small billows.
    float thickness = max(.0,depth) + .25*max(.0,24.-abs(depth))*max(.0,1.-abs(depth)/24.);
    return sigma*profile.y*thickness;
}
vec3 reflectedFog(vec3 sky, vec3 ray, float depth) {
    if (depth <= 0.)
        return sky;
    float access = exp(-.5*depth/max(.11,beamDirection().y));
    return mix(fogLight(ray,access),sky,exp(-depth/max(.065,ray.y)));
}
#endif
