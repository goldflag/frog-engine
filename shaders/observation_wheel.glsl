// London Eye, in site coordinates before the chart's east scale. The matching
// CPU rotation lives in observation_wheel.hpp. Clockwise from the west bank.
void turnWheel(inout vec3 p, inout vec3 n, vec2 orbit, bool capsule) {
    const vec3 south = vec3(-.130526192, 0., .991444861); // 7.5 degrees
    float a = mod(frame.forwardTime.w, 1800.) * radians(.2);
    float c = cos(a) - 1., s = sin(a);
    mat2 delta = mat2(c, -s, s, c);
    vec2 step = delta * orbit;
    p += south * step.x;
    p.y += step.y;
    if (!capsule) {
        vec2 tilt = delta * vec2(dot(n, south), n.y);
        n += south * tilt.x;
        n.y += tilt.y;
    }
}
