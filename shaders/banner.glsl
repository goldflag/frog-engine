#ifndef FROG_BANNER
#define FROG_BANNER
// Pinned cloth with a travelling fold. Both sides and the shadow draw
// use the same local displacement. A slack flag hangs below the halyard.
vec3 banner(vec3 p, inout vec3 n, inout vec2 uv) {
    float signum = uv.x > 8. ? -1. : 1.;
    if (signum < 0.)
        uv.x -= 16.;
    vec3 mast = p - vec3(n.z, 0., -n.x) * (uv.x * signum);
    vec2 wind = frame.wind.xy;
    float speed = length(wind);
    vec2 axis = speed < .001 ? vec2(.99,.14) : wind / speed;
    vec2 side = vec2(-axis.y,axis.x);
    float span = uv.x;
    uv /= vec2(4.18,2.20);
    float pull = smoothstep(.3, 6.8, speed);
    float phase = span * 2.56 - frame.wind.w * min(11., 1.32 + speed * .84) + .61 * uv.y;
    float fold = sin(phase) + .33 * sin(1.91 * phase + 2.7 * uv.y);
    float stretch = mix(.29, .91, pull);
    mast.xz += span * (axis * stretch + side * (.081 * fold + .064 * sin(phase * .48)));
    mast.y -= span * (mix(.84,.054,pull) + .053 * sin(phase * .71 + 1.2 * uv.y));
    float slope = .084 * fold + .21 * span * (cos(phase) + .63 * cos(1.91 * phase + 2.7 * uv.y));
    side = side * stretch - axis * slope;
    n = normalize(vec3(side.x, -.11 * fold, side.y)) * signum;
    return mast;
}
#endif
