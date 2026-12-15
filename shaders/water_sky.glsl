#ifndef FROG_WATER_SKY
#define FROG_WATER_SKY

// Reflections use the filled sky hemisphere even when its source is
// behind the viewer. The glint is a separate beam through the sun column.
vec3 waterSky(vec3 reflected, vec3 normal, vec2 offset, float heightM, vec3 sky, vec3 light, float sunY,
              float rangeM, float roughness, out float transmission) {
    float mu = max(0., dot(reflected, normal));
    float alt = max(0., heightM) * .001;
    vec2 column = exp(-alt * invScale) / (invScale * sqrt(vec2(mu * mu) + vec2(.0015, .00035)));
    vec3 clear;
    if (frame.eye.y < skyCeilingMetres) {
        clear = skyReflection(reflected,roughness,2.).rgb;
    } else {
        clear = airAt(vec3(0.), reflected, column, alt + 1.45, sunY) + sky * .095;
    }
    transmission = 1.;
    float fog = marineDepth(offset,heightM);
    if (fog > 0.) {
        clear = reflectedFog(clear,reflected,fog);
        transmission = exp(-fog/max(.084,beamDirection().y));
    }
    float enabled = weatherVisibility();
    if (enabled <= 0. || frame.weather.x <= 0.)
        return clear;

    float dip = dot(offset, offset) * frame.world.y / (1. + normal.y);
    vec3 point = vec3(offset.x, -dip, offset.y) + normal * heightM;
    transmission = sunTransmission(point - vec3(0.,frame.eye.y,0.));
    float layer = frame.weather.z;
    float base = frame.weather.y;
    float thickness = clamp(base + layer - heightM, .0, layer);
    if (thickness <= 0.)
        return clear;

    float rise = base + layer - .75 * thickness - heightM;
    float along = 2. * rise / (mu + sqrt(mu * mu + 2. * rise * frame.world.y));
    vec3 direction = normalize(point + reflected * along);
    vec4 cloud = skyReflection(direction,roughness,1.);
    float near = 1. - smoothstep(4800.,16800.,rangeM);
    float sheet = smoothstep(.63,.96,frame.weather.x) * enabled;
    // At grazing angles a ray can be too long for the local weather
    // volume. Continue the veil across the horizon under a closed sky.
    vec3 haze = (sky*vec3(1.28,1.12,1.) + light*.09) * (1. - .56 * weatherRain());
    float distant = 1. - near * (1. - smoothstep(21000.,53000.,along));
    clear = mix(clear,haze,sheet*distant);
    float blend = enabled * near;
    return clear * (1. - cloud.a * blend) + cloud.rgb * blend;
}

#endif
