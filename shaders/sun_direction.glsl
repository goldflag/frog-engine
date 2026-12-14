#ifndef FROG_SUN_DIRECTION
#define FROG_SUN_DIRECTION
#include "frame.glsl"
#include "air_model.glsl"

// Lift the apparent solar centre by the same near-horizon bending angle
// used for the downwelling beam. Well away from the horizon the angular
// correction is negligible. Height is in km.
vec3 apparentDirection(float height, vec3 source) {
    float y = source.y;
    float lifting = (refracted(height,y) - y) * smoothstep(-.085,-.018,y);
    return normalize(source + vec3(0.,lifting,0.));
}
vec3 apparentSun(float height) {
    return apparentDirection(height, frame.sun.xyz);
}
#endif
