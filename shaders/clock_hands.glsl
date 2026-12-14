#ifndef FROG_CLOCK_HANDS
#define FROG_CLOCK_HANDS

// The local basis is east, up, south. Project the sun on the equator
// to recover hour angle, then include the dial's longitude relative to
// the camera. Solar noon and solar midnight both point straight up.
vec3 clockPoint(vec3 p, vec3 n, vec2 uv) {
    bool minute = uv.y > 8.;
    float y = uv.y - (minute ? 16. : 0.);
    vec3 right = vec3(n.z, 0., -n.x);
    vec3 pivot = p - right * uv.x - vec3(0., y, 0.);
    float ha = atan(-frame.sun.x, dot(frame.sun.yz, frame.globe.xy));
    ha += (pivot.x - frame.site.x) / max(1., frame.site.z);
    float a = (minute ? 24. : 2.) * ha;
    vec2 q = vec2(cos(a) * uv.x + sin(a) * y, cos(a) * y - sin(a) * uv.x);
    return pivot + right * q.x + vec3(0., q.y, 0.);
}
#endif
