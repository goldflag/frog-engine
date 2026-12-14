#ifndef FROG_PHENOLOGY_COLOR
#define FROG_PHENOLOGY_COLOR

// Leaf reflectances in linear light. Chlorophyll loss first exposes the
// yellows. Only some trees develop deep reds. The last leaves dry to
// ochre and copper. Sunny tips lead the more sheltered inner leaves.
vec3 seasonalPigment(vec3 green, float stage, float variety, float light, float outer) {
    if (stage < 0.) {
        vec3 young = mix(vec3(.121, .177, .048), vec3(.186, .238, .083), variety);
        vec3 leaf = mix(green, young * (.82 + .36 * light), min(1., -stage) * (.68 + .28 * outer));
        // Negative values below -1 carry the short blossom phase.
        vec3 flower = mix(vec3(.46, .255, .233), vec3(.73, .584, .516), variety);
        return mix(leaf, flower, smoothstep(1., 1.84, -stage));
    }
    vec3 straw = mix(vec3(.249, .139, .046), vec3(.438, .295, .054), smoothstep(.09, .43, variety));
    vec3 russet = mix(vec3(.286, .115, .036), vec3(.217, .053, .029), smoothstep(.69, .91, variety));
    vec3 turning = mix(straw, russet, smoothstep(.51, .74, variety));
    float progress = stage + .32 * (outer - .5) + .38 * (light - .56);
    turning = mix(turning, vec3(.205, .089, .030), smoothstep(1.04, 1.42, progress));
    return mix(green, turning, smoothstep(.05, .99, progress));
}

vec3 seasonalLeaves(vec3 pigment, float brightness, vec3 local) {
    if (growthStage.y == 0. || brightness < .13)
        return pigment;
    float outer = smoothstep(.24, .94, length(local.xz) + .39 * local.y);
    return seasonalPigment(pigment, growthStage.y, growthStage.z, brightness, outer);
}
#endif
