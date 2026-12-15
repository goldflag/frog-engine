#ifndef FROG_WEATHER
#define FROG_WEATHER
#include "cloud_field.glsl"
#include "cloud_projection.glsl"
#include "cirrus.glsl"
#include "precipitation.glsl"

#include "cloud_screen.glsl"
#include "aerial.glsl"
#include "night_radiance.glsl"

layout(binding = 47) uniform texture2DArray weatherLight;
vec4 weatherLighting(vec3 p) {
    return textureLod(sampler2DArray(weatherLight, repeatLinear), p, 0.);
}

#include "relief.glsl"
#include "uplift_grid.glsl"

#include "beam_grid.glsl"
vec4 readBeam(vec3 uv) {
    return weatherLighting(uv);
}

// A ground sample can cover several pixels. Longer frozen exposures
// already integrate a moving lattice. In flight and short exposures,
// reconstruct a quadratic B-spline with a continuous first derivative.
// Two equally weighted linear taps per axis give the three weights
// (1-f)^2/2, 1/2+f*(1-f), f^2/2.
vec4 groundColumn(vec2 uv, vec2 size) {
    vec2 edge = .5/size;
    if (frame.metering.z >= 4.)
        return weatherLighting(vec3(clamp(uv,edge,1.-edge),7.));
    vec2 p = uv*size;
    vec2 f = fract(p);
    vec2 centre = floor(p)+.5;
    vec2 a = clamp((centre-(1.-f)*(1.-f))/size,edge,1.-edge);
    vec2 b = clamp((centre+f*f)/size,edge,1.-edge);
    return .25*(weatherLighting(vec3(a,7.))+weatherLighting(vec3(b,7.))+
                weatherLighting(vec3(a.x,b.y,7.))+weatherLighting(vec3(b.x,a.y,7.)));
}

float groundShadow(vec3 local, float height, float across, float coarse) {
    float weight = groundBeamWeight();
    float z = dot(local,frame.forwardTime.xyz);
    if (weight <= 0. || z <= 0. || height > cloudLimits().x)
        return coarse;
    vec2 screen = vec2(dot(local,frame.rightTan.xyz)/frame.rightTan.w,
                       -dot(local,frame.upTan.xyz)/frame.upTan.w)/z;
    vec2 size = vec2(textureSize(sampler2DArray(weatherLight,repeatLinear),0).xy);
    vec2 uv = .5+.5*screen + groundBeamShift()/size;
    vec4 sun = groundColumn(uv,size);
    // Only use this estimate for the ground it represents. A mountain
    // or another surface crossing the same ray uses the world cascades.
    weight *= smoothstep(.95,1.,sun.a);
    weight *= 1.-smoothstep(75.,495.,abs(height-sun.z));
    weight *= 1.-smoothstep(1.,1.04,max(abs(screen.x),abs(screen.y)));
    return mix(coarse,mix(sun.x,sun.y,across),weight);
}
// Surface coordinates are in the camera's east, up, south frame. Undo
// parallax to find where the sun ray crosses the tangent plane.
float sunTransmission(vec3 local) {
    if (beamDirection().y <= -.075)
        return 1.;
    float y = frame.eye.y + local.y;
    float height = y + .5 * frame.world.y * dot(local.xz, local.xz);
    float mist = exp(-marineDepth(local.xz,height)/max(.084,beamDirection().y));
    float enabled = weatherVisibility();
    if (enabled <= 0. || frame.weather.x <= 0.)
        return mist;
    vec2 limits=cloudLimits();
    float h=(height-limits.x)/max(1.,limits.y-limits.x);
    if (h >= 1.)
        return mist;
    vec2 point = local.xz - beamDirection().xz * (y / max(.079,beamDirection().y));
    float radius = max(abs(point.x),abs(point.y));
    float expected = 1. - smoothstep(.06,.91,frame.weather.x);
    float beam = mix(expected,1.,smoothstep(.26,.94,h));
    if (radius < .49*outerBeamSpan) {
        vec4 light = beamColumn(point,radius);
        float u = 1. + max(0.,h) * 3.;
        if (h < 0. && hasScud())
            u = smoothstep(frame.scud.y,frame.scud.y + frame.scud.z,height);
        int n = min(3,int(floor(u)));
        float second = n == 3 ? 1. : light[n+1];
        float direct = mix(light[n],second,u-float(n));
        beam = mix(direct,beam,smoothstep(.30*outerBeamSpan,.49*outerBeamSpan,radius));
    }
    float across = hasScud() ? smoothstep(frame.scud.y,frame.scud.y+frame.scud.z,height) : 1.;
    beam = groundShadow(local,height,across,beam);
    return mist * mix(1.,beam,enabled * cloudReach(length(local)));
}

float weatherShadow(vec3 local) {
    float contrast = (.49 + .24 * smoothstep(.64, .97, frame.weather.x)) *
                     smoothstep(-.04,.175,beamDirection().y);
    return 1. - (1. - sunTransmission(local))*contrast;
}

// Cloud redistributes daylight across the sky. Keep skylight on the
// shaded side of buildings, desaturating it under a wet, deep deck.
vec3 surfaceSky(float heightM) {
    vec3 clear = skylight();
    float below = 1. - smoothstep(frame.weather.y, frame.weather.y + max(1.,frame.weather.z), heightM);
    float fraction = smoothstep(.1, .91, frame.weather.x) * weatherVisibility() * below;
    float light = dot(clear,vec3(.2126,.7152,.0722));
    vec3 diffuse = vec3(.755,.90,1.085) * light * (1. - .56 * weatherRain());
    vec3 ambient = mix(clear, diffuse, fraction);
    // A second, upward source in the urban boundary layer. Retain its
    // colour on faces hidden from direct street lights. Use the coarse
    // emission field so individual windows cannot feed back into the sky.
    if (frame.sun.y < .01 && heightM < 2400.) {
        float flux = textureLod(earthPhoto,frame.globe.zw,1.03).a;
        float night = 1. - smoothstep(-.145,.01,frame.sun.y);
        float trapped = (.014+.011*fraction)*exp(-max(.0,heightM)*.0021);
        ambient += vec3(1.,.897,.797) * (night*trapped*flux*flux);
    }
    return ambient;
}

vec3 cloudFill(float heightM,vec2 offset) {
    float enabled=weatherVisibility();
    if (enabled<=0. || frame.weather.x<=0. || beamDirection().y<=0.) return vec3(0.);
    float h=heightM/max(1.,frame.weather.y+.6*frame.weather.z);
    float under=1.-smoothstep(.34,1.,h);
    // Reproject the compact lobe with receiver height, just as in the
    // direct column. Broad side illumination changes more gradually.
    vec2 shift=beamDirection().xz*(max(.0,heightM)/max(.22,beamDirection().y));
    vec2 p=(offset-.62*shift+beamPhase(lightMapSpan))/lightMapSpan;
    float edge=1.-smoothstep(.32,.49,max(abs(p.x),abs(p.y)));
    if(edge*under<=0.) return vec3(0.);
    vec2 uv=vec2(.75,.25)+.5*p;
    return weatherLighting(vec3(uv,6.)).rgb*(edge*under*enabled);
}
vec3 surfaceSky(float heightM,vec2 offset) {
    return surfaceSky(heightM)+cloudFill(heightM,offset);
}

// Interreflection off the ground and neighbouring walls. The beam can
// be absent for kilometres under a solid deck. Then the remaining bounce
// comes from the diffuse vault and is attenuated alongside it in rain.
vec3 groundFill(float heightM, float solar) {
    float below = 1. - smoothstep(frame.weather.y,frame.weather.y+max(1.,frame.weather.z),heightM);
    float veil = weatherVisibility() * below * smoothstep(.28,.93,frame.weather.x);
    float indirect = 1. - veil * (.79 + .15 * weatherRain());
    return vec3(.032,.027,.020) * indirect * smoothstep(-.08,.35,solar);
}

float skyAzimuth(vec3 ray) {
    if (ray.x == 0. && ray.z == 0.)
        return .5;
    return .5 + atan(ray.x,ray.z) / TAU;
}

// The reflected cloud color is premultiplied and excludes the clear sky.
// Both layers use the same packed filter strips, each half the previous size.
vec4 skyCone(vec2 angles, float level, float layer) {
    float scale = exp2(level);
    float edge = .5 / float(textureSize(sampler2DArray(weatherLight, repeatLinear),0).x);
    float top = 1. - 1. / scale;
    vec2 uv = vec2(angles.x / scale, top + clamp(angles.y / scale, edge, .5/scale-edge));
    return weatherLighting(vec3(uv,layer));
}
vec4 skyReflection(vec3 ray,float roughness, float layer) {
    vec2 direction = vec2(skyAzimuth(ray), asin(clamp(ray.y,0.,1.))/PI);
    float level = clamp(log2(max(1.,90.*roughness)),0.,3.);
    vec4 lower = skyCone(direction,floor(level),layer);
    vec4 upper = skyCone(direction,ceil(level),layer);
    return mix(lower,upper,fract(level));
}

vec3 cloudLayer(vec3 light, vec3 ray, float limit, float enabled, out float contact) {
    contact = limit;
    float bottom=cloudLimits().x;
    if(hasScud()) bottom=min(bottom,frame.scud.y);
    float top = frame.weather.y + frame.weather.z;
    if (iceVolume(frame.eye.y) > 0.)
        top = max(top, iceHeights.y);
    vec2 chord = layerChord(ray.y, limit, vec2(bottom, top));
    if (chord.y - chord.x < 1.)
        return light;
    vec3 depths;
    vec4 cloud = visibleCloud(limit,depths);
    if (cloud.a < .0001)
        return light;
    float opacity = cloud.a * enabled;
    surfaceFraction *= 1. - opacity;
    contact = mix(min(limit, cloudRange()), min(depths.y, limit), smoothstep(.24, .88, opacity));
    return light * (1. - opacity) + cloud.rgb * enabled;
}

// Estimate the ground emission under the visible part of the bank, not
// under the camera. At night a harbour can be dark between two bright
// shores. Thick fog selects the near side of the interval, while a thin
// layer admits light from the full column.
vec3 mistGlow(vec3 ray, float contact, float marine, float haze) {
    float dusk = 1. - smoothstep(-.15,.05,frame.sun.y);
    if (dusk <= 0. || haze <= .0001)
        return vec3(0.);
    float broad = min(5400.,contact * .4);
    float light = urbanEmission(ray,broad,1.);
    if (marine > 0.) {
        vec2 band = layerChord(ray.y,contact,vec2(-3.,155.));
        if (band.y > band.x) {
            float t = mix(band.x,band.y,.52/(1.+.21*haze));
            vec2 angle = angularDelta(groundNormal(ray.xz*t));
            float local = localRadiance(urbanEmission(ray,t,0.),angle,450.+.067*t);
            float lit = 1.-exp(-.71*local);
            light = mix(light,.12*light+1.72*lit,marine);
        }
    }
    return vec3(.034,.021,.012) * (light*dusk);
}

vec3 weatherVolume(vec3 light, vec3 ray, float limit) {
    surfaceFraction = 1.;
    float original = dot(light, photopic);
    // A visibility report can describe mist in an otherwise clear sky.
    float strength = frame.stream.w * weatherRange();
    float fog = frame.weather.w;
    if (strength <= 0. || (frame.weather.x <= 0. && fog <= 0.))
        return light;
    float enabled = weatherVisibility();
    float contact = limit;
    float marine = marineLayer();
    vec2 column = vec2(0.);
    if (enabled > .0 && frame.weather.x > .0) {
        light = cloudLayer(light, ray, limit, enabled, contact);
        if (airWeight() > .0 && marine <= 0.) {
            column = airColumn(ray, contact);
            light = shafts(light, ray, column);
        }
    }
    if (fog > 0.) {
        // Integrate an exponential marine layer in closed form. The small
        // slope limit is the horizontal optical path at the eye altitude.
        float invDepth = mix(.00085, .0034, marine);
        float end = min(contact, 55000.);
        float a = max(0., frame.eye.y) * invDepth;
        float curvature = end * (.5 * frame.world.y) * (1. - ray.y * ray.y);
        float b = max(0., frame.eye.y + end * (ray.y + curvature)) * invDepth;
        float mass = end * (abs(b - a) < .001 ? exp(-a) : (exp(-a) - exp(-b)) / (b - a));
        float wet = weatherRain();
        float haze = mass * .001 * fog * strength * (1. - .45 * wet);
        if (wet > 0. && column.x > 0.) {
            float rain = smoothstep(.0,.53,wet) * airWeight() * smoothstep(.0,.11,column.x);
            haze = mix(haze, .41*haze + column.x*fog*strength*1.02,rain);
        }
        float deck = smoothstep(.53,.90,frame.weather.x);
        vec3 mist = surfaceSky(.0)*vec3(1.33,1.13,1.);
        mist += beamLight(.25) * (.22*(1.-deck));
        // The rain column scatters illumination from the entire visible
        // vault. The irradiance at a shaded wall already includes a wet
        // deck discount and cannot be used a second time at the horizon.
        float diffuse = dot(skyAt(frame.sun.y),vec3(.2126,.7152,.0722));
        vec3 rainy = vec3(.88,.972,1.08) * (diffuse * (.83-.28*wet));
        if (wet > 0. && column.x > 0.) {
            float direct = min(1.,column.y/max(.01,column.x));
            // Use the illuminated fraction of the rain integral at
            // this depth. A nearby wall or a shadow breaks the arc.
            vec3 phase = vec3(.85,.93,1.)*.132 + rainbowPhase(ray);
            rainy += phase * beamLight(.38) * direct;
        }
        mist = mix(mist*(1.-.14*deck),rainy,wet);
        // Humid upslope air scatters light before reaching saturation.
        // The field shares the anchored terrain lattice used by the
        // cloud ray. Limit the path below cloud and near the updraft.
        if(enabled>0. && frame.weather.x>.0 && frame.weather.x<.85) {
            float reach=min(7600.,end);
            vec2 uv=.25+(ray.xz*(.71*reach/upliftPitch())+upliftPhase())/384.;
            vec4 lift=weatherLighting(vec3(uv,6.));
            float humid=lift.y*(.15+.85*smoothstep(.13,.67,lift.x));
            float ground=max(.0,frame.eye.y+.71*ray.y*reach);
            float inland=1.-smoothstep(100.,930.,ground-lift.z);
            float altitude=1.-smoothstep(frame.weather.y,frame.weather.y+1140.,ground);
            float moist=humid*inland*altitude*enabled*(1.-smoothstep(.50,.85,frame.weather.x));
            float scatter=moist*reach*.000113;
            vec3 blue=surfaceSky(.0)*vec3(1.34,1.22,1.18)+beamLight(.25)*vec3(.058,.071,.110);
            mist=mix(mist,blue,scatter/max(.0001,haze+scatter));
            haze+=scatter;
        }
        if (marine > 0.) {
            float residual = haze * (1. - .935 * marine);
            vec2 bank = airColumn(ray, contact);
            haze = residual + bank.x;
            float weight = bank.x / max(.001, haze);
            mist = mix(mist, fogLight(ray,mix(.50,bank.y,weight)),marine);
        }
        mist += mistGlow(ray,contact,marine,haze);
        float transmission = exp(-haze);
        surfaceFraction *= transmission;
        light = mix(mist, light, transmission);
    }
    light = precipitation(light, ray, limit, contact);
    surfaceFraction = clamp(surfaceFraction * original / max(.00001, dot(light, photopic)), 0., 1.);
    return light;
}
#endif
