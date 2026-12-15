#ifndef FROG_SKY_RADIANCE
#define FROG_SKY_RADIANCE
#include "cloud_field.glsl"

// Distances in km. The tangent concentrates samples along the thin sunlit
// slice of sky at dusk. The same path supplies the globe and both sky views.
vec3 skyRadiance(vec3 ray, float r, float height, float start, float end, out vec3 trans, out vec3 normal) {
    float b = (r + height) * ray.y;
    float c = height * (2. * r + height);
    float closest = clamp(-b, start, end);
    vec2 phase = phaseFunctions(ray);
    vec3 origin = vec3(0., r + height, 0.);
    normal = normalize(origin + ray * closest);
    float inversion = frame.stream.w * weatherRange() * marineLayer();
    vec3 glow = groundBounceAt(ray, dot(normal, frame.sun.xyz), height * 1000.);
    glow += twilightAirAt(ray, dot(normal, frame.sun.xyz), height * 1000.);
    // When looking along the boundary layer toward a distant town,
    // the sodium/LED mix is scattered back from a low dome of haze.
    if (height < 7. && frame.sun.y < -.012) {
        float lamp=urbanEmission(ray,14100.,.23);
        float along=exp(-16.*max(.0,ray.y)-height*.72);
        float deep=1.-smoothstep(-.188,-.012,frame.sun.y);
        glow += vec3(.065,.027,.008) * (lamp * lamp * along * deep);
    }
    trans = vec3(1.);
    vec3 scatter = vec3(0.);
    // Integrate the second source through the same curvature, ozone
    // and aerosol column. This lights the reflected sky as well.
    vec2 lunar = airPhase(dot(ray,frame.moon.xyz));
    // More samples around the tangent where density rises sharply. Integrate
    // attenuated source from front to back so Earth's shadow climbs the sky
    // and sunlight still reaches the high stratosphere after local sunset.
    // The narrow tangent at sunset needs extra samples across the
    // moving solar terminator. The eye and waterline tables are small.
    int steps = height < skyCeiling ? 24 : 14;
    float side = (start + end - 2. * closest) / max(end - start, .001);
    for (int i = 0; i < steps; ++i) {
        float u = (float(i) + .5) / float(steps);
        float t = mix(start, end, u + side * (u * u - u));
        float dt = (1. + side * (2. * u - 1.)) * (end - start) / float(steps);
        float rr = c + t * (t + 2. * b);
        float alt = max(0., rr / (r + sqrt(max(r * r + rr, 0.))));
        vec2 density = exp(-alt * invScale);
        float mu = dot(origin + ray * t, frame.sun.xyz) / (r + alt);
        vec3 molecular = rayleigh * density.x;
        float haze = aerosolLoss() * density.y * (1. - .67 * inversion);
        vec3 total = haze + molecular;
        vec3 loss = total + ozoneDensity(alt) * ozone;
        vec3 direct = (phase.x * molecular + phase.y * haze * albedoMie) * sunlightAt(alt,mu);
        vec3 diffuse = (molecular+albedoMie*haze) * (atmosphereAt(alt,mu,1) + glow);
        if (frame.celestial.z > 0.) {
            float moon = dot(origin + ray * t, frame.moon.xyz) / (r + alt);
            direct += (lunar.x*molecular+lunar.y*haze*albedoMie) * beamLightAt(alt,moon);
            diffuse += (molecular+albedoMie*haze) * atmosphereAt(alt,moon,1) * lunarFlux();
        }
        vec3 filtered = trans * exp(-dt * loss);
        scatter += (trans - filtered) * (direct + diffuse) / max(loss, vec3(1.e-7));
        trans = filtered;
    }
    return scatter;
}

float skyHorizon(float height) {
    float r = .001 / frame.world.y;
    return -asin(sqrt(max(0., height * (2. * r + height))) / (r + height));
}

#endif
