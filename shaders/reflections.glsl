#ifndef FROG_REFLECTIONS
#define FROG_REFLECTIONS

vec2 projectPixel(vec3 p) {
    return .5 + p.xy * (.5 / max(.001, p.z)) / vec2(frame.rightTan.w, frame.upTan.w);
}
vec3 viewAxis(vec3 dir) {
    return vec3(dot(frame.rightTan.xyz, dir), -dot(frame.upTan.xyz, dir), dot(frame.forwardTime.xyz, dir));
}

// Trace the local street and storefronts in the visible depth image.
// The city-height field in the material shader remains the environment
// for misses, off-screen geometry and rough, distant surfaces.
vec4 reflectionHit(vec2 uv, vec3 p, vec3 normal, float phase, bool road) {
    vec3 ray = reflect(normalize(p), normal);
    float distanceM = min(105., .58 * p.z + 58.);
    if (ray.z < -.001)
        distanceM = min(distanceM, (p.z - .58) / -ray.z);
    if (distanceM <= .2)
        return vec4(0.);
    // The reciprocal depth of a projected line is linear in screen space.
    // Clip the ray to the frame before allocating its samples.
    vec3 end = p + distanceM * ray;
    vec2 delta = projectPixel(end) - uv;
    vec2 edge = (mix(vec2(.001), vec2(.999), greaterThan(delta, vec2(0.))) - uv);
    vec2 reach = abs(edge) / max(abs(delta), vec2(.00001));
    float limit = min(1., min(reach.x, reach.y));
    float lengthPx = length(delta * frame.viewport.xy);
    if (limit * lengthPx < 3.)
        return vec4(0.);

    float begin = max(2.5 / lengthPx, .003);
    float last = begin;
    vec2 slope = vec2(1. / p.z, 1. / end.z - 1. / p.z);
    for (int i=0; i<15; ++i) {
        float fraction = (float(i) + .38 + phase * .62) / 15.;
        float t = mix(begin, limit, fraction * (.21 + .79 * fraction));
        vec2 q = uv + t * delta;
        float depth = depthAt(q);
        float z = 1. / (slope.x + slope.y * t);
        if (z > depth + max(.017,.0014 * z)) {
            // Refine the first crossing. A discontinuity to a pole or car
            // well in front of the ray is an occlusion, never a hit.
            float a = last, b = t;
            for (int j=0; j<4; ++j) {
                float mid = (a+b) * .5;
                float dist = depthAt(uv + delta * mid);
                if (1. / (slope.x + slope.y * mid) > dist)
                    b = mid;
                else
                    a = mid;
            }
            q = uv + b * delta;
            float actual = depthAt(q);
            float error = (1. / (slope.x + slope.y * b)) - actual;
            float confidence = 1. - smoothstep(.1, .45 + actual*.041, error);
            vec2 fade = smoothstep(vec2(0.), vec2(.047), min(q,1.-q));
            confidence *= fade.x * fade.y * smoothstep(2.5, 16., b * lengthPx);
            if (confidence <= .01)
                break;
            // A shallow, anisotropic filter for the puddle's uneven surface.
            // Shift between samples to resolve fine reflections temporally.
            float blur = road ? min(4.5, .47 + .009 * b * lengthPx) : .61;
            vec2 stepUV = vec2(.55, blur) / frame.viewport.xy;
            q += (phase - .5) * stepUV;
            vec3 rgb = .5 * textureLod(sceneColor,q,0.).rgb;
            rgb += .25 * (textureLod(sceneColor,q-stepUV,0.).rgb + textureLod(sceneColor,q+stepUV,0.).rgb);
            return vec4(rgb,confidence);
        }
        last=t;
    }
    return vec4(0.);
}

// Resolve short sun shadows which fall below a world shadow texel. This
// is confined to the first few metres of each ray and fades into the map.
float contactSun(vec3 p, vec3 n, float phase) {
    if (p.z > 135. || frame.shadow.w == 0. || frame.sun.y < .04)
        return 1.;
    vec3 sun = viewAxis(frame.sun.xyz);
    float cosine = dot(sun,n);
    float weight = smoothstep(.035,.43,cosine) * (1.-smoothstep(65.,135.,p.z));
    weight *= 1. - .82 * frame.stream.w * smoothstep(.51,.93, frame.weather.x);
    if (weight<.04)
        return 1.;
    float detail = max(0.,frame.shadow.w - 1.) * (1.-smoothstep(36.,84.,p.z));
    float span = mix(clamp(.047*p.z+1.,1.,4.),.93,detail);
    float texel = 2. * p.z * frame.upTan.w / frame.viewport.y;
    float blocked = 0.;
    for(int i=0;i<7;i++){
        float t = (float(i) + .31 + .69*phase) / 7.;
        vec3 point = p + sun * (span * t * (.28+.72*t)) + n * (.012+texel*.79);
        if(point.z<.5)break;
        vec2 uv = projectPixel(point);
        if(max(abs(uv.x-.5),abs(uv.y-.5))>.498)break;
        float delta = point.z-depthAt(uv);
        float thickness = (.105+.24*t) * (1.-.52*detail) + 2.4*texel;
        float hit = smoothstep(.006+.41*texel,.018+.85*texel,delta);
        hit *= (1. - smoothstep(thickness*.6,thickness,delta));
        blocked = max(blocked, hit * (1. - t*t));
        if (blocked > .94)
            break;
    }
    return 1.-.53 * weight * blocked;
}
#endif
