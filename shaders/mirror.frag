#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "district.glsl"
#include "city_light.glsl"
layout(location = 0) in vec3 origin;
layout(location = 1) flat in vec3 normal;
layout(location = 2) in vec3 uv;
layout(location = 3) flat in uvec3 style;
layout(location = 0) out vec4 reflected;
layout(set = 0, binding = 14) uniform texture2D shorePhoto;
void main() {
    bool coast = style.z == 20u;
    if(style.z==0x42414e4bu){
        float bank=origin.y-atlas.reflection.x;
        if(bank<.034)discard;
        vec3 woodland=mix(vec3(.106,.089,.067),vec3(.052,.084,.041),smoothstep(.1,1.4,bank));
        vec3 sky=surfaceSky(origin.y,relativePoint(origin).xz);
        vec3 direct=beamLight(origin.y*.001)*(.48*max(0.,beamDirection().y)*sunTransmission(relativePoint(origin)));
        reflected=vec4(woodland*(sky+direct),1.);
        return;
    }
    if (origin.y < (coast ? .75 : atlas.reflection.x))
        discard;
    // Coarse shoreline triangles straddle narrow channels and piers.
    // Clip them using the actual local elevation before reflecting land.
    float alpha = 1.;
    if (coast) {
        alpha = smoothstep(.35, 7., bayHeight(origin.xz, 0.)) * smoothstep(.6, 8., origin.y);
        if (alpha < .01)
            discard;
    }
    uint rgb = style.x;
    vec3 paint = vec3((rgb >> 16) & 255u, (rgb >> 8) & 255u, rgb & 255u) / 255.;
    paint *= paint;
    if (coast)
        paint = .035 + textureLod(sampler2D(shorePhoto, bayLinear), origin.xz / baySpan + .5, 3.).rgb;
    if (style.z == 10u || style.z == 4u)
        paint *= .59;
    if (style.z == 1u || style.z == 8u)
        paint = vec3(.08, .12, .16);
    float direct = coast ? .63 * max(.0, beamDirection().y) : max(0., dot(normal, beamDirection()));
    vec3 color = paint * (surfaceSky(origin.y,relativePoint(origin).xz) + beamLight(0.) * (direct * sunTransmission(relativePoint(origin))));
    float night = 1. - smoothstep(-.08, .085, frame.sun.y);
    if (style.z == 5u || style.z == 6u)
        color += (style.z == 6u ? vec3(1.7,.016,.008) : paint*1.8) *
                 (.07 + night + .55 * max(weatherRain(),snowfall()));
    if (night > 0. && !coast) {
        if (style.z == 10u || style.z == 4u) {
            vec2 grid = uv.xy / vec2(2.1, 3.73);
            vec2 pane = step(vec2(.18, .22), fract(grid));
            color += night * interior(floor(grid), style.y, (style.x & 0x01000000u) != 0u,
                                      (style.x & 0x04000000u) != 0u, grid.y < 1., pane.x * pane.y, .26);
        }
        if (style.z == 9u)
            color += night * paint;
        color += night * (floodLight(origin,normal,paint,style.z) +
                          landmarkLight(origin,normal,paint,style.z,style.y,uv));
    }
    float dist = length(origin.xz - frame.site.xy);
    // Long reflected rays pass through a second near-surface air column.
    float mist = 1. - exp(-dist * (coast ? .00034 : .00012));
    vec3 horizon = surfaceSky(origin.y,relativePoint(origin).xz) * vec3(2.5, 1.9, 1.36);
    reflected = vec4(mix(color, horizon, mist) * alpha, alpha);
}
