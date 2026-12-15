#version 450
#extension GL_GOOGLE_include_directive : require
#include "frame.glsl"
#include "local_light.glsl"
#include "screen_geometry.glsl"
#include "reflections.glsl"
layout(set = 0, binding = 5) uniform sampler2D indirectLight;
layout(set = 0, binding = 3) uniform sampler2D history;
layout(set = 0, binding = 9) uniform sampler2DArray resolvedClouds;
layout(location = 0) out vec4 outHistory;

#include "history_filter.glsl"
vec4 historyTap(vec2 uv) {
    return textureLod(history,uv,0.);
}

// Weight nearby cells by their image distance and distance to the
// current receiver plane. A foreground branch must not shade the road.
vec4 surfaceLight(vec3 p, vec3 normal, float stepM) {
    vec2 at = (gl_FragCoord.xy - indirectOrigin()) * .25;
    vec2 base = round(at);
    vec4 value = vec4(0.);
    float weights = 0.;
    for (int i=0; i<9; i++) {
        vec2 offset = vec2(i%3-1,i/3-1);
        vec2 cell = clamp(base + offset,vec2(0.),vec2(textureSize(indirectLight,0)-1));
        vec2 q = indirectUV(cell);
        vec3 d = viewPoint(q,depthAt(q)) - p;
        float error = abs(dot(d,normal));
        float plane = .002 + 1.6*stepM + .00018*p.z;
        vec2 r = base + offset - at;
        float weight = max(0.,1.-dot(r,r)*.39);
        weight *= weight * (1.-smoothstep(plane*.18,plane,error));
        weight *= 1. - smoothstep(.17 + 15.*stepM, .52 + 68.*stepM, abs(d.z));
        value += texelFetch(indirectLight,ivec2(cell),0) * weight;
        weights += weight;
    }
    return value / max(.57,weights);
}

// The last few pixels cover details thinner than one indirect-light cell.
float contactOcclusion(vec2 uv, vec3 p, vec3 normal, float stepM) {
    float angle = frame.sampleInfo.w * .47 + .32;
    vec2 dir = vec2(cos(angle),sin(angle));
    float total = 0.;
    for (int i=0; i<6; ++i) {
        vec2 q = uv + round(dir * (i%2==0 ? 2.1 : 4.4)) / frame.viewport.xy;
        vec3 d = viewPoint(q,depthAt(q)) - p;
        float lengthM = length(d);
        float contribution = max(.0, dot(normal,d)/max(.0001,lengthM) - .065);
        total += contribution * (1.-smoothstep(.06+4.*stepM, .32+14.*stepM, lengthM));
        dir = mat2(.5,.8660254,-.8660254,.5) * dir;
    }
    return total * .297;
}

vec3 localLighting(vec2 uv, float z, float material, vec3 radiance, out float reflected) {
    reflected = 0.;
    if (distantSurface(z) || material == skipLocalLight)
        return radiance;
    vec3 p = viewPoint(uv,z);
    float stepM = 2. * z * frame.upTan.w / frame.viewport.y;
    float confidence;
    vec3 normal = surfaceNormal(uv,p,stepM,confidence);
    if (confidence <= .0)
        return radiance;
    float noise = fract(52.982 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715))) +
                        frame.sampleInfo.w * .618034);
    float phase = fract(3.71 * noise);
    float estimated = smoothstep(.06, .58, dot(normal, viewAxis(frame.sun.xyz))) * .57;
    estimated *= 1. - .83 * frame.stream.w * smoothstep(.49,.94,frame.weather.x);
    vec2 diffuse = vec2(estimated, clamp(sqrt(localY(radiance)*.45), .018, .58));
    if (material >= .5 && material < 1.)
        diffuse = mix(diffuse, diffuseTerms(material), 1. - smoothstep(240., 415., z));
    float sunShadow = 1.;
    if (z < 185. && frame.world.w == 0.) {
        if (diffuse.x > .035)
            sunShadow = contactSun(p,normal,phase);
        if (material>1.01 || material<0.) {
            bool road = material>1.;
            vec3 n = normal;
            if (road) {
                vec3 up=viewAxis(vec3(0.,1.,0.));
                n=normalize(mix(up,normal,.28));
            }
            vec4 reflection = reflectionHit(uv,p,n,phase,road);
            reflected = (road?material-1.:-material) * reflection.a * (1.-smoothstep(85.,185.,z));
            radiance = mix(radiance, reflection.rgb, reflected);
        }
    }
    vec4 indirect = surfaceLight(p,normal,stepM);
    float contact = contactOcclusion(uv,p,normal,stepM);
    float total = max(indirect.a * 1.13, contact) + .21 * min(contact,indirect.a);
    vec3 bounce = indirect.rgb;
    float reliability = confidence * surfaceWeight(material) * (1. - smoothstep(1250.,4200.,z)) * (1. - .83*reflected);
    float loss = reliability * min(.79, total) * (1. - .91*diffuse.x);
    float shadow = (1.-sunShadow) * diffuse.x * reliability;
    vec3 result = radiance * clamp(1. - loss - shadow, .15, 1.);
    if (z < 142.) {
        // Keep the receiver's hue. Limit very bright donors (direct view
        // of a lamp, water glints) before compensating for the blocked sky.
        vec3 tint = clamp(radiance / max(.0005, localY(radiance)), .16, 2.45);
        vec3 incoming = bounce * (tint * diffuse.y) * .73;
        float limit = loss * (.00025 + .74 * localY(radiance));
        incoming *= min(1., limit / max(.00001, localY(incoming)));
        result += incoming * (1. - smoothstep(64.,142.,z));
    }
    return result;
}
void main() {
    vec2 px = 1. / frame.viewport.xy;
    vec2 uv = gl_FragCoord.xy * px;
    vec4 sampleColor = texelFetch(sceneColor, ivec2(gl_FragCoord.xy), 0);
    // Faded terrain and the background share the same depth for history,
    // regardless of whether a distant patch reached the rasterizer.
    float z = sampleColor.a == 0. ? 75000000. : depthAt(uv);
    float reflected;
    vec3 center = localLighting(uv, z, sampleColor.a, sampleColor.rgb, reflected);
    vec4 result = vec4(center, log2(z));
    if (frame.metering.z > 0.) {
        // The only difference between these frames is the sample itself.
        // Neighbourhood clipping would discard subpixel lamps, railings
        // and highlights in the water. Integrate in linear light first.
        if (frame.sampleInfo.z > 0.) {
            vec3 last = texelFetch(history, ivec2(gl_FragCoord.xy), 0).rgb;
            result.rgb = mix(last, result.rgb, 1. / (frame.sampleInfo.w + 1.));
        }
    } else if (frame.sampleInfo.z > 0.) {
        vec3 p = viewPoint(uv, z);
        vec4 rel = vec4(p.z * frame.forwardTime.xyz + p.x * frame.rightTan.xyz - p.y * frame.upTan.xyz,
                        z < 1.e7 ? 1. : 0.);
        // Depth still belongs to the terrain or the background when a
        // moving bank hides it. Follow the parcel for opaque cloud. At a
        // thin silhouette neither motion describes the whole pixel.
        float coverage = 0.;
        // A large translation can invalidate the interleaved estimate
        // while retaining the displacement for this final reprojection.
        // Disabled cloud passes always clear all four components.
        bool hasCloudMotion = any(notEqual(frame.cloudHistory,vec4(0.)));
        float veil = 1. - surfaceWeight(sampleColor.a);
        if (hasCloudMotion && veil > .0) {
            vec4 range = textureLod(resolvedClouds,vec3(uv,1.),0.);
            float lengthM = max(1.,length(rel.xyz));
            float distanceM = 1000.*range.y / max(.0001,range.a);
            if (distanceM < lengthM && range.a > .01) {
                coverage = min(veil,range.a);
                if (coverage > .56) {
                    float scale = max(.1,distanceM) / lengthM;
                    rel = vec4(rel.xyz*scale + frame.cloudHistory.xyz,0.);
                    result.a = log2(z*scale);
                }
            }
        }
        vec3 old = vec3(dot(frame.lastX, rel), dot(frame.lastY, rel), dot(frame.lastZ, rel));
        vec2 from = .5 + .5 * old.xy / max(.001, old.z);
        if (old.z > 0. && max(abs(from.x - .5), abs(from.y - .5)) < .5) {
            vec4 prev = textureLod(history, from, 0.);
            vec3 low = center * (1. - .43 * reflected), high = center * (1. + .72 * reflected);
            for (int k = 0; k < 8; k++) {
                const vec2 offsets[8] = vec2[](vec2(1, 0), vec2(0, 1), vec2(-1, 0), vec2(0, -1), vec2(1, 1),
                                               vec2(-1, -1), vec2(1, -1), vec2(-1, 1));
                vec3 v = textureLod(sceneColor, uv + offsets[k] * px, 0.).rgb;
                low = min(low, v);
                high = max(high, v);
            }
            // Rejection is strongest at disocclusions. Keep a small amount
            // of history on subpixel cables even when their depth alternates.
            float mismatch = abs(prev.a - log2(old.z));
            float moving = length((from - uv) * frame.viewport.xy);
            float stable = 1. - smoothstep(.015, .14, mismatch);
            float amount = mix(.72, .89, stable);
            // Fine cirrus is evaluated directly in the sky. Its threads
            // slide against the distant background with camera motion.
            // Shed history once the ice moves by an appreciable pixel.
            if (z > 1.e7 && hasCloudMotion && frame.eye.y < 9100.) {
                vec3 ray = normalize(rel.xyz);
                float lateral = length(cross(ray,frame.cloudHistory.xyz));
                float span = max(1400.,10500.-frame.eye.y);
                float drift = lateral*max(0.,ray.y)*frame.viewport.y/(2.*frame.upTan.w*span);
                amount *= 1. - .88*(1.-coverage)*smoothstep(.12,1.34,drift);
            }
            amount *= 1. - 1.94*coverage*(1.-coverage)*smoothstep(.1,5.,moving);
            amount *= 1. - .53*coverage*smoothstep(1.,10.,moving);
            amount *= 1. - .61 * smoothstep(1., 22., moving) * (1. - stable);
            amount *= 1. - .8 * smoothstep(45., 200., moving);
            // Occlusion can darken a shaded wall. It cannot darken the sky
            // exposed when the camera crosses the silhouette of a wall.
            float aoFloor = 1. - .17 * stable * surfaceWeight(sampleColor.a) * (1. - smoothstep(1300., 4200., z));
            // Reconstruct colour in interleaved flight. Preserve the
            // original depth test at disocclusions and the fresh rays
            // from a rapid crossing of a nearby bank.
            if (frame.cloudHistory.w > 0. && coverage > .12 && moving > .015)
                prev.rgb = mix(prev.rgb,cubicHistory(from,frame.viewport.xy,.55).rgb,coverage);
            vec3 oldColor = clamp(prev.rgb, low * aoFloor - .002, high + .002);
            result.rgb = mix(center, oldColor, min(frame.sampleInfo.z, amount));
        }
    }
    outHistory = result;
}
