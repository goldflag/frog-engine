#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"

layout(location = 0) out vec4 color;

// An optically thin, wind-stretched ice layer at 10.5 km. Fade the long,
// grazing paths into the horizon and the layer itself as the eye approaches.
vec3 cirrus(vec3 ray, vec3 sky) {
    const float height = 10500.0;
    float above = height - frame.eye.y;
    if (above <= 0.0 || ray.y <= 0.0) return sky;
    float radius = 1.0 / frame.world.y;
    float b = ray.y * (radius + frame.eye.y);
    float c = above * (2.0 * radius + height + frame.eye.y);
    float distanceM = c / (b + sqrt(b * b + c));
    if (distanceM >= 98000.0) return sky;
    vec2 p = (frame.eye.xz + ray.xz * distanceM) * 0.001;
    p -= vec2(0.019, 0.007) * frame.forwardTime.w;
    p = mat2(0.94, -0.342, 0.342, 0.94) * p;

    float spread = lattice(p / 22.0).x;
    float curl = lattice(p / 6.7).x;
    float billow = lattice(p / 1.93).x;
    p += vec2(2.0 * curl, 5.2 * spread + 2.45 * curl + 0.61 * billow);
    float body = lattice(p / vec2(9.5, 4.3)).x;
    float streaks = lattice(p / vec2(3.8, 1.14)).x;
    float wisps = lattice(p / vec2(1.48, 0.37)).x;
    float ice = smoothstep(-0.07, 0.64, 0.68 * spread + 0.31 * curl + 0.68 * body
                                        + 0.36 * streaks + 0.18 * wisps + 0.15 * billow);
    float fade = smoothstep(0.0, 2500.0, above) * (1.0 - smoothstep(39000.0, 98000.0, distanceM));
    float toward = max(dot(ray, frame.sun.xyz), 0.0);
    vec3 light = skylight() + sunlight(10.5) * (0.59 + 0.47 * toward * toward);
    return mix(sky, max(light, sky), 0.15 * ice * fade);
}

void main() {
    vec3 ray = viewRay();
    color = displayColor(cirrus(ray, background(ray)));
}
