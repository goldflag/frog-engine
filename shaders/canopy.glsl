#ifndef FROG_CANOPY
#define FROG_CANOPY
// The foliage seen in water and the main view uses the same pigments.
// A stand shares some traits while shade leaves, exposed tips and the
// handful of new shoots on the same branch have different reflectance.
vec3 canopyPigment(float seed, float vigor, float bud, float height, float open, bool pine) {
    float upland = smoothstep(620., 1810., height);
    float latitude = abs(.5 - frame.globe.w) * 180.;
    float warm = (1. - smoothstep(21., 43., latitude)) * (1. - upland);
    float coast = (frame.site.w == 1.) ? 1. : 0.;
    float young = smoothstep(.42, .93, .73 * bud + .28 * open);
    float light = .74 * seed + .26 * vigor;
    if (growthStage.w == -2.) {
        vec3 sage = mix(vec3(.053, .079, .068), vec3(.137, .158, .113), light);
        return sage * mix(.78, 1.24, young);
    }
    if (pine) {
        vec3 pigment = mix(vec3(.046, .063, .038), vec3(.092, .113, .056), light);
        pigment *= 1. + upland * vec3(.08, .04, -.07) + coast * vec3(-.09, -.087, .27);
        return pigment * (1. + vec3(.21, .20, .11) * young);
    }
    vec3 deep = mix(vec3(.052, .078, .043), vec3(.064, .082, .064), coast);
    vec3 fresh = mix(vec3(.102, .136, .046), vec3(.133, .139, .087), coast);
    vec3 pigment = mix(deep, fresh, light);
    pigment *= mix(vec3(.83, .91, 1.04), vec3(1.05, 1.06, .89), vigor);
    pigment *= 1. + warm * vec3(-.13, -.165, .108) + upland * vec3(.13, .06, .017);
    // Coastal vegetation mixes fresh green shoots with duller leaves
    // and stands of older, slightly bronzed growth. Retain a cooler
    // colour for the wetter forest at higher elevations.
    float tropical = 1. - smoothstep(23., 34., latitude);
    float maritime = tropical * (1. - smoothstep(80., 490., height));
    float bronze = smoothstep(.17, .45, abs(vigor - seed));
    pigment *= 1. + tropical * vec3(.174, -.036, .058)
                + maritime * (vec3(.192, .184, .137) + bronze * vec3(.124, .018, -.074));
    return pigment * mix(vec3(.96, .98, .96), vec3(1.24, 1.18, 1.05), young);
}
#endif
