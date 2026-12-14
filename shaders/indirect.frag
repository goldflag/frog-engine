#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "local_light.glsl"
#include "screen_geometry.glsl"
layout(location = 0) out vec4 incident;

// A view-space slice cuts a Lambertian hemisphere in an arc. Integrate
// n.v*cos(t)*sin(t) + n.t*sin(t)^2 from the nearest visible horizon
// back to the receiver plane. Each direction can replace the sky once.
float coveredArc(float h, float floorAngle, vec2 n) {
    return max(0., .5 * (n.x*h*h + n.y*(floorAngle - acos(h) + h*sqrt(max(0., 1.-h*h)))));
}
float localHorizon(vec2 uv, vec3 p, vec3 v, vec3 normal, vec2 dir, vec2 sliceN, float stepM,
                   float phase, float reach, inout vec3 bounce) {
    float plane = clamp(-sliceN.y * inversesqrt(max(.000001, dot(sliceN,sliceN))), -1., 1.);
    float horizon = plane;
    vec2 source = uv;
    float distance2 = 0.;
    float skyWeight = 0.;
    vec3 up = vec3(frame.rightTan.y, -frame.upTan.y, frame.forwardTime.y);
    for (int j = 0; j < 5; ++j) {
        // Preserve close contact even when much of the outer ring lies
        // beyond the viewport. Reject disconnected foreground silhouettes.
        const float fractions[5] = float[](0., .029, .124, .37, .82);
        float radius = (2.5 + (reach-2.5) * fractions[j]) * (.83 + phase * .34);
        vec2 offset = round(dir * max(1., radius));
        vec2 q = uv + offset / frame.viewport.xy;
        vec3 d = viewPoint(q,depthAt(q)) - p;
        float d2 = dot(d,d);
        float inv = inversesqrt(max(1.e-10,d2));
        float height = dot(d,v)*inv;
        float width = length(offset)*stepM;
        float connected = 1. - smoothstep(.044 + 1.1*width, .19 + 4.1*width, abs(d.z));
        float weight = connected * (1. - smoothstep(8., 169., d2));
        weight *= smoothstep(.032, .123, dot(d,normal)*inv);
        weight *= 1. - smoothstep(.29*reach, 1.09*reach, radius);
        vec2 edge = min(q,1.-q) * frame.viewport.xy;
        weight *= smoothstep(0., 3. + .12*radius, min(edge.x, edge.y));
        float h = mix(plane, height, weight);
        if (h > horizon) {
            source = q;
            horizon = h;
            distance2 = d2;
            // An upward source subtends the bright sky. Pavement at the
            // foot of a wall replaces a much dimmer part of its hemisphere.
            skyWeight = .29 + .71*smoothstep(-.73, .15, dot(up,d)*inv);
        }
        phase = fract(phase + .618034);
    }
    if (horizon <= plane + .001)
        return 0.;
    float blocked = coveredArc(clamp(horizon,-1.,1.), acos(plane), sliceN);
    if (blocked > .005 && p.z < 142. && distance2 < 64.) {
        vec4 donor = textureLod(sceneColor, source, 0.);
        vec3 received = donor.rgb * surfaceWeight(donor.a);
        bounce += min(received, vec3(1.6)) * (blocked * (1. - smoothstep(1.,64.,distance2)));
    }
    return blocked * skyWeight;
}


void main() {
    incident = vec4(0.);
    vec2 uv = indirectUV(floor(gl_FragCoord.xy));
    float z = depthAt(uv);
    if (distantSurface(z))
        return;
    float material = textureLod(sceneColor,uv,0.).a;
    if (material == 0. || material == skipLocalLight)
        return;
    vec3 p = viewPoint(uv, z);
    float stepM = 2. * z * frame.upTan.w / frame.viewport.y;
    float confidence;
    vec3 normal = surfaceNormal(uv,p,stepM,confidence);
    if (confidence <= .0)
        return;
    float noise = fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715))) +
                        frame.sampleInfo.w * .618034);
    float phase = fract(3.71 * noise);
    vec3 v = -normalize(p);
    float angle = (.28 + .34*noise + fract(frame.sampleInfo.w*.381966)) * (PI/4.);
    vec2 dir = vec2(cos(angle),sin(angle));
    float reach = clamp(14. / stepM, 6., .199 * frame.viewport.y);
    float total = 0.;
    vec3 bounce = vec3(0.);
    for (int i = 0; i < 4; ++i) {
        vec3 axis = normalize(vec3(dir,0.) - v * dot(v.xy,dir));
        vec2 n = vec2(max(.0,dot(v,normal)), dot(axis,normal));
        total += localHorizon(uv,p,v,normal,dir,n,stepM,phase,reach,bounce);
        total += localHorizon(uv,p,v,normal,-dir,vec2(n.x,-n.y),stepM,1.-phase,reach,bounce);
        dir = mat2(.70710678,.70710678,-.70710678,.70710678) * dir;
        phase = fract(phase + .381966);
    }
    incident = vec4(bounce,total) * (.25*confidence);
}
