#ifndef FROG_CLOUD_SCREEN
#define FROG_CLOUD_SCREEN
#include "cloud_projection.glsl"
#include "repeat.glsl"
layout(binding = 45) uniform texture2DArray cloudImage;

// Both radiance and distances are stored premultiplied by opacity. A
// bilinear tap on a thin edge must not move a far cloud to the camera.
vec4 cloudFetch(vec2 uv, int layer) {
    vec2 edge = .5 / vec2(textureSize(sampler2DArray(cloudImage, repeatLinear), 0).xy);
    return textureLod(sampler2DArray(cloudImage, repeatLinear),
                      vec3(clamp(uv, edge, 1. - edge), float(layer)), 0.);
}

// Opaque receivers and additive lights must see the same cloud at the
// same depth. A light in front of the bank retains its full intensity.
vec4 visibleCloud(float limit, out vec3 depths) {
    depths = vec3(limit);
    vec2 uv = (gl_FragCoord.xy - frame.sampleInfo.xy + cloudJitter()) / frame.viewport.xy;
    vec4 cloud = cloudFetch(uv, 0);
    if (cloud.a < .0001)
        return vec4(0.);
    depths = cloudFetch(uv, 1).xyz * (1000. / cloud.a);
    float ratio = smoothstep(depths.x, max(depths.x + 1., depths.z), limit);
    float visible = mix(smoothstep(depths.x, max(depths.x+1.,depths.y), limit),
                        ratio, .64);
    // The march stops at about one percent transmission. Continue this
    // shoulder to opacity for the direct solar beam behind an opaque bank.
    float stop = smoothstep(.958,.987,cloud.a);
    return vec4(cloud.rgb, mix(cloud.a, 1., stop)) * visible;
}
#endif
