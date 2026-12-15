#version 450
#extension GL_GOOGLE_include_directive : require
#include "terrain_height.glsl"
#include "night_radiance.glsl"
#include "observation_wheel.glsl"
layout(location = 0) in vec4 source;
layout(location = 0) out vec2 uv;
layout(location = 1) flat out vec3 tint;
layout(location = 2) flat out vec2 run;

#include "runway_lights.glsl"

// Each source is relative to a night map page. Invert the small
// Mercator displacement before projection so the geodetic position is
// independent of the local city chart or a change of tile at the eye.
void roadLamp() {
    gl_Position = vec4(0.,0.,-1.,1.);
    tint = vec3(0.);
    int index = int(source.w) - 1024;
    bool mainRoad = index < 64;
    float tiles = mainRoad ? 8. : 2.;
    uvec4 entry = lightPages[index];
    vec2 offset = vec2(entry.xy) * tiles - frame.mercator.xy;
    if (abs(offset.x) > 4096.)
        offset.x -= sign(offset.x)*8192.;
    offset += source.xy * tiles;
    vec2 d = (offset - frame.mercator.zw) * (TAU / 8192.);
    float c = frame.globe.x, s = frame.globe.y;
    float sh = d.y * (1. + d.y*d.y/6.);
    float ch = .5*d.y*d.y;
    float lat = c * (sh - s*ch) / (1. + s*(s*ch - sh));
    lat *= 1. - lat*lat/3.;
    float parallel = c / (1. + ch - s*sh);
    vec2 angle = vec2(d.x,lat);
    vec2 eastSouth = 6371000. * vec2(d.x*(1.-d.x*d.x/6.)*parallel, lat*(1.-lat*lat/6.)-.5*s*parallel*d.x*d.x);
    vec3 n = groundNormal(eastSouth);
    float dip = dot(eastSouth,eastSouth)*frame.world.y / (1.+n.y);
    vec3 rel = vec3(eastSouth.x,-dip-frame.eye.y,eastSouth.y);
    float dist = length(rel);
    float range = mainRoad ? 66000. : 35000.;
    uvec3 traits = (uvec3(uint(source.z)) >> uvec3(0,8,16)) & 255u;
    bool taxi = traits.z >= 254u;
    if ((!taxi && dist < 1070.) || dist >= range)
        return;
    float vis = (taxi ? 1. : smoothstep(1100.,3100.,dist))*(1.-smoothstep(.66*range,range,dist));
    float fine = 1.-smoothstep(16100.,30000.,frame.eye.y);
    PageSample page;
    if (lookupPage(offset,12,12.,true,page))
        fine *= page.weight;
    else
        fine = 0.;
    if (mainRoad) {
        if (fine >= .999 || !lookupPage(offset,10,12.,true,page))
            return;
        vis *= (1.-fine)*page.weight;
    } else {
        vis *= fine;
    }
    if (vis < .001)
        return;
    float light = 0.;
    if (taxi) {
        // Only infer lamps at reported lighted airports. A taxiway
        // crossing a runway must not interrupt its threshold pattern.
        bool lit = false;
        for (uint i=0u; i<runwayInfo.x; ++i) {
            Runway r = runways[i];
            float edge = runwayEdge(r,runwayPoint(r,angle));
            if (edge < 8.) return;
            if (edge < 1420. && (uint(r.marking.w)&65536u)!=0u)
                lit=true;
        }
        if (!lit || dist > 15900.) return;
    } else {
        light = textureLod(earthPhoto,mapUV(angle),0.).a;
        light = localRadiance(light*light, angle, 0.);
        if (light < .003 || (runwayInfo.x != 0u && onPavement(angle,24.)))
            return;
    }
    float lift = taxi ? (traits.z==254u?.11:.47)+min(3.6,dist*.00024) : float(traits.z);
    float h = terrainHeight(eastSouth,angle,chartLocation(angle)) + lift;
    float height = mirrorPass ? 2.*atlas.reflection.x-h : h;
    vec4 clip = frame.viewProj * vec4(rel+n*height,1.);
    if (mirrorPass)
        clip = mirrorClip(clip);
    if (clip.w <= 0. || any(greaterThan(abs(clip.xy),vec2(1.03*clip.w))))
        return;
    float power = float(traits.x)/255.;
    float led = smoothstep(.21,.86,float(traits.y)/255.);
    vec3 lamp = mix(vec3(1.,.37,.061),vec3(.72,.95,1.),led);
    float dusk = 1.-smoothstep(-.16,.025,frame.sun.y);
    float column = dist * mix(1.,.24,smoothstep(200.,10500.,frame.eye.y));
    float haze = exp(-column*(.000058+.0015*(frame.weather.w*frame.stream.w)));
    float pixel = 2.*frame.upTan.w*clip.w/frame.viewport.y;
    if (taxi) {
        vec3 color = traits.z==254u ? vec3(.009, .97, .30) : vec3(.014, .143, 1.28);
        float radius = 2.82+min(9.,.073/max(pixel,.001));
        float gain = .196 * haze*dusk*vis/(1.+pixel*pixel*.178);
        tint = color*gain*(1.-smoothstep(9650.,15900.,dist));
        clip.xy += uv * radius*(2./frame.viewport.xy)*clip.w;
        gl_Position = clip;
        return;
    }
    float footprint = (mainRoad ? 25. : 8.) / max(1.,pixel);
    float gain = min(1.,footprint*footprint) * (mainRoad ? 1.5 : 1.);
    // Upward emission from ground pools is foreshortened. Near the
    // horizon both foreground occlusion and a longer aerosol path make
    // only the brightest exposed fixtures visible between buildings.
    float up = max(.0,(frame.eye.y - h - dip)/dist);
    float angular = .026 + .974*smoothstep(.01,.30,up);
    float brightness = (.094 + 13.6*power*power*power) * light * angular;
    tint = lamp*brightness*gain*haze*dusk*vis;
    float width = (mirrorPass ? 3.9 : 2.47) + .97*smoothstep(.0,.18,up);
    clip.xy += uv * width * (2. / frame.viewport.xy) * clip.w;
    gl_Position = clip;
}

// Draw one depth-tested ribbon per lit suspender. The projected width
// includes the sensor footprint, even when a single diode is unresolved.
// Fade the line toward the tower when the span is viewed end-on.
void cable(vec3 foot, float height) {
    vec4 a = projectObject(foot);
    vec4 b = projectObject(foot + vec3(0.,height,0.));
    vec4 clip = uv.y > 0. ? b : a;
    vec2 axis = (b.xy * a.w - a.xy * b.w) * frame.viewport.xy;
    float dist = max(.5,.5*(a.w+b.w));
    float pixel = 2. * frame.upTan.w * dist / frame.viewport.y;
    float cells = height * 3.3;
    float width = min(14.,.18/max(.001,pixel)) + (mirrorPass ? 4.3 : 2.6);
    vec2 across = vec2(-axis.y,axis.x)/max(.001,length(axis));
    clip.xy += across * uv.x * width * (2. / frame.viewport.xy) * clip.w;
    clip.z *= dist / max(.5,dist-.26);
    // Blue-white emitters face away from the deck. The smooth, slow
    // variations are local to the catenary, stable when the camera moves.
    vec2 eye = frame.site.xy-foot.xz;
    float side = dot(eye,vec2(-.763,-.646))/max(1.,length(eye));
    float front = smoothstep(-.016,.19,side);
    float dusk = 1.-smoothstep(-.115,.025,frame.sun.y);
    float fog = exp(-dist*(.00038 + .0011*(frame.weather.w*frame.stream.w)));
    float energy = dusk * fog * (1.-smoothstep(4700.,8400.,dist));
    float along = dot(foot.xz,vec2(.646,-.763));
    float ribbon = .60 + .40 * sin(along*.0073 + frame.forwardTime.w*.23);
    float beam = (.64+.36*ribbon) * (.22+.78*front);
    float response = min(1.,.61 / max(.001,pixel));
    tint = vec3(.82,.965,1.) * beam * energy * response * (mirrorPass ? 1.97 : 1.39);
    run = vec2(cells,along);
    gl_Position = clip;
}
void main() {
    const vec2 corners[6] =
        vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));
    uv = corners[gl_VertexIndex];
    vec3 p = source.xyz;
    run = vec2(0.);
    if (source.w >= 2048.) {
        runwayLight();
        return;
    }
    if (source.w >= 1024.) {
        roadLamp();
        return;
    }
    if (frame.site.w == 1. && source.w > 4. && source.w < 512.) {
        cable(p,source.w-4.);
        return;
    }
    bool wheel = false;
    bool bank = source.w >= 512.;
    if (frame.site.w == 4. && !bank) {
        uint code = uint(abs(source.w));
        vec4 placement = atlas.landmarks[(code & 255u)-1u];
        if (placement.w <= 0.) {
            tint = vec3(0.);
            gl_Position = vec4(0.,0.,-1.,1.);
            return;
        }
        wheel = code > 256u;
        if (wheel) {
            vec3 ignore = vec3(0.);
            vec2 radius = vec2(dot(p.xz,vec2(-.130526192,.991444861)),p.y-70.2);
            turnWheel(p,ignore,radius,false);
        }
        p.x *= placement.w;
        p += placement.xyz;
    }
    vec4 clip = projectObject(p);
    float dist = max(.5, clip.w);
    // Place the glow just in front of its housing. Buildings, the bridge
    // and the shore still occlude lamps on the far side.
    clip.z *= dist / max(.5, dist - 1.);
    float pixelSize = 2. * frame.upTan.w * dist / frame.viewport.y;
    float pixels = 4.6 + min(14., .47 / pixelSize);
    if (bank) {
        // Recede to a subpixel source. Do not let a row of distant
        // lanterns form an uninterrupted glowing bar along the shore.
        pixels = 3.8 + min(15., .69 / pixelSize);
        if (mirrorPass)
            pixels *= 1.36;
    }
    clip.xy += uv * pixels * (2. / frame.viewport.xy) * clip.w;
    float energy = (1. - smoothstep(-.115, .025, frame.sun.y)) * (1. - smoothstep(5500., 14000., dist));
    float haze = 1. / (1. + dist * .00037);
    vec3 lamp = source.w < 0. ? vec3(2.4, .042, .008) : vec3(1.55, 1.12, .55);
    if (wheel)
        lamp = vec3(2.9,.84,1.91);
    if (frame.site.w == 1. && source.w == 2.)
        lamp = vec3(1.05,1.11,1.09) * (mirrorPass ? 2.34 : 1.);
    if (bank) {
        const vec3 tint[4] = vec3[](vec3(1.,.56,.21),vec3(1.,.71,.38),
                                    vec3(.54,.91,.73),vec3(1.,.89,.72));
        uint city = uint(source.w) - 512u;
        lamp = (city == 2u ? 1.28 : 3.87) * tint[city];
        energy *= 1. - smoothstep(2400., 3320., dist);
        haze = 1. / (1. + dist * (.00023 + .001 * (frame.weather.w*frame.stream.w)));
    }
    tint = lamp * haze * energy * (mirrorPass ? 1.18 : 1.);
    gl_Position = clip;
}
