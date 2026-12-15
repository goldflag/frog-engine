#ifndef FROG_HISTORY_FILTER
#define FROG_HISTORY_FILTER

// Repeated bilinear reprojection softens a moving cloud edge. Combine
// each pair of inner cubic weights into one linear tap per axis. Omit
// the four small corner products and normalise the five remaining taps.
// Callers clip the result to the current frame's neighbourhood.
vec4 historyTap(vec2 uv);
vec4 cubicHistory(vec2 uv, vec2 size, float tension) {
    vec2 p = uv*size - .5;
    vec2 f = fract(p);
    vec2 t = f*(1.-f);
    // The cloud sampler repeats. Keep the entire footprint in bounds.
    if (max(t.x,t.y) < .009 || any(lessThan((.5-abs(uv-.5))*size,vec2(1.5))))
        return historyTap(uv);

    vec2 a = -tension*t*(1.-f);
    vec2 c = -tension*t*f;
    vec2 b = 1.-a-c;
    vec2 right = tension*f + (3.-2.*tension + (tension-2.)*f)*f*f;
    vec2 centre = floor(p)+.5;
    vec2 middle = (centre+right/b)/size;
    vec2 lo = (centre-1.)/size;
    vec2 hi = (centre+2.)/size;
    vec4 x = a.x*historyTap(vec2(lo.x,middle.y)) + c.x*historyTap(vec2(hi.x,middle.y));
    vec4 y = a.y*historyTap(vec2(middle.x,lo.y)) + c.y*historyTap(vec2(middle.x,hi.y));
    vec4 sum = b.x*b.y*historyTap(middle) + b.y*x + b.x*y;
    return sum / (b.x+b.y-b.x*b.y);
}
#endif
