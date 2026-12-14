#ifndef FROG_WEATHER
#define FROG_WEATHER
#include "cloud_field.glsl"
#include "cirrus.glsl"
#include "precipitation.glsl"

layout(binding = 45) uniform texture2DArray cloudImage;

float weatherJitter() {
    // Direct MSAA has no history to integrate the eight depth offsets.
    if (!temporalScene)
        return .5;
    // Cycle through the centres of eight depth strata in the same number of
    // frames as the temporal resolve. Adjacent pixels visit in different order.
    uvec2 pixel = uvec2(gl_FragCoord.xy);
    // All eight lanes occur in a 3 x 3 resolve neighbourhood.
    float lane = float((pixel.x + 3u * pixel.y) & 7u);
    return fract((lane + .5 + 5. * frame.sampleInfo.w) * .125);
}
layout(binding = 47) uniform texture2DArray weatherLight;
vec4 weatherLighting(vec3 p) {
    return textureLod(sampler2DArray(weatherLight, repeatLinear), p, 0.);
}

#include "relief.glsl"
#include "uplift_grid.glsl"

// Surface coordinates are in the camera's east, up, south frame. Undo
// parallax to find where the sun ray crosses the tangent plane.
float sunTransmission(vec3 local) {
    float enabled = weatherVisibility();
    if (enabled <= 0. || frame.weather.x <= 0. || beamDirection().y < -.075)
        return 1.;
    float y = frame.eye.y + local.y;
    float height = y + .5 * frame.world.y * dot(local.xz, local.xz);
    vec2 limits=cloudLimits();
    float h=(height-limits.x)/max(1.,limits.y-limits.x);
    if (h >= 1.)
        return 1.;
    vec2 uv = .5 + (local.xz - beamDirection().xz * (y / max(.079,beamDirection().y))) / lightMapSpan;
    float radius = max(abs(uv.x-.5),abs(uv.y-.5));
    float expected = 1. - smoothstep(.06,.91,frame.weather.x);
    float beam = mix(expected,1.,smoothstep(.26,.94,h));
    if (radius < .49) {
        vec4 light = weatherLighting(vec3(uv,0.));
        float u = 1. + max(0.,h) * 3.;
        if (h < 0. && hasScud())
            u = smoothstep(frame.scud.y,frame.scud.y + frame.scud.z,height);
        int n = min(3,int(floor(u)));
        float second = n == 3 ? 1. : light[n+1];
        float direct = mix(light[n],second,u-float(n));
        beam = mix(direct,beam,smoothstep(.35,.49,radius));
    }
    return mix(1.,beam,enabled);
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
    vec2 p=(offset-.62*shift)/lightMapSpan;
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

// Both radiance and distances are stored premultiplied by opacity. A
// bilinear tap on a thin edge must not move a far cloud to the camera.
vec4 cloudFetch(vec2 uv, int layer) {
    vec2 edge = .5 / vec2(textureSize(sampler2DArray(cloudImage, repeatLinear), 0).xy);
    return textureLod(sampler2DArray(cloudImage, repeatLinear),
                      vec3(clamp(uv, edge, 1. - edge), float(layer)), 0.);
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
    vec2 uv = (gl_FragCoord.xy - frame.sampleInfo.xy) / frame.viewport.xy;
    vec4 cloud = cloudFetch(uv, 0);
    if (cloud.a < .0001)
        return light;
    vec3 depths = cloudFetch(uv, 1).xyz * (1000. / cloud.a);
    float ratio = smoothstep(depths.x, max(depths.x + 1., depths.z), limit);
    float visible = mix(smoothstep(depths.x, max(depths.x+1.,depths.y), limit),
                        ratio, .64);
    // The march stops at about one percent transmission. Continue this
    // shoulder to opacity for the direct solar beam behind an opaque bank.
    float stop = smoothstep(.958,.987,cloud.a);
    float opacity = mix(cloud.a, 1., stop) * enabled * visible;
    surfaceFraction *= 1. - opacity;
    contact = mix(min(limit, cloudRange), min(depths.y, limit), smoothstep(.24, .88, opacity));
    return light * (1. - opacity) + cloud.rgb * (enabled * visible);
}

// Integrate the occlusion of the forward-scattered solar lobe between the
// camera and cloud base. Each sample on that segment projects along the sun
// to the same cloud field as the ground shadows. Dense stratus has no gaps.
vec3 shafts(vec3 light, vec3 ray, float limit) {
    float solar = frame.sun.y;
    float height = (hasScud() ? frame.scud.y : frame.weather.y) - frame.eye.y;
    float t = min(min(limit, 18000.), height / max(ray.y, .01));
    float facing = dot(frame.sun.xyz, ray);
    if (height < 10. || t < 650. || solar < .015 || solar > .75 || facing < .62 || frame.weather.x < .15 ||
        frame.weather.x > .83)
        return light;
    float shadow = 0.;
    float jitter = weatherJitter();
    for (int i = 0; i < 6; ++i) {
        float u = (float(i) + jitter) * (1. / 6.);
        shadow += 1. - sunTransmission(ray * (u * t));
    }
    float forward = smoothstep(.62, .98, facing);
    float weight = smoothstep(.015, .08, solar) * (1. - smoothstep(.50, .75, solar)) *
                   smoothstep(650., 4800., t) * smoothstep(.15, .37, frame.weather.x) *
                   (1. - smoothstep(.63, .83, frame.weather.x)) * smoothstep(10., 140., height);
    float mist = 1. - exp(-t * .000055);
    return light * (1. - (.77 * shadow / 6.) * weight * mist * forward);
}
// Wind drags a dense, shallow layer of moisture under a variable inversion.
// The chord terminates at the nearest visible surface, so a mountain or a
// bridge tower can break through while the road below disappears.
vec2 fogBank(vec3 ray, float limit, float sigma) {
    // Include the full crest relief and the 33 m soft edge above it.
    vec2 chord = layerChord(ray.y, limit, vec2(-5., 200.));
    if (chord.y <= chord.x)
        return vec2(0., 1.);
    CloudField field = cloudField();
    vec3 axis = field.eastUpSouth * ray;
    float curve = (.5 * frame.world.y) * (1. - ray.y * ray.y);
    // Keep several samples across the shallow sheet even from a high eye.
    float growth = .17 * min(1., 300. / max(300., frame.eye.y));
    WeatherMarch march = startMarch(chord, max(0., frame.eye.y - 200.), 30., growth);
    float jitter = .5 + .22 * (weatherJitter() - .5);
    float optical = 0.;
    float light = 0.;
    float trans = 1.;
    for (int i = 0; i < 40; ++i) {
        vec2 interval = nextInterval(march, chord);
        float width = max(0., interval.y - interval.x);
        float t = interval.x + jitter * width;
        float h = frame.eye.y + t * (ray.y + curve * t);
        vec3 delta = axis * t + field.eastUpSouth[1] * frame.eye.y;
        vec2 p = field.pattern + cellPattern(delta - h * field.eastUpSouth[1]);
        float coast = textureLod(rockMap, p * 5., 0.).r;
        float roll = textureLod(rockMap, p * 23., 0.).r;
        float detail = 1. - smoothstep(160., 960., width);
        float crest = mix(.52, cellular((field.origin + delta) * (1. / 2048.)), .45 + .55 * detail);
        float water = smoothstep(.34, .77, .46 * coast + .36 * roll + .18 * crest);
        float ripple = textureLod(rockMap, p.yx * vec2(-58., 64.), 0.).r;
        float top = 4. + 114. * water + 54. * (crest - .45) + 34. * detail * (ripple - .5);
        float fog = (.09 + 2.35 * water) * smoothstep(-33., 30., top - h);
        float depth = fog * sigma * width;
        optical += depth;
        float filtered = trans * exp(-depth);
        float vertical = fog * max(0., top - h) / max(.26, frame.sun.y);
        float rim = exp(-.021 * vertical);
        light += (trans - filtered) * (.22 + .97 * rim + .33 * (crest - .42));
        trans = filtered;
        if (trans < .007 || interval.y >= chord.y)
            break;
    }
    return vec2(optical, light / max(1. - trans, .00001));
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
    if (enabled > .0 && frame.weather.x > .0) {
        light = cloudLayer(light, ray, limit, enabled, contact);
        light = mix(light, shafts(light, ray, contact), enabled);
    }
    if (fog > 0.) {
        // Integrate an exponential marine layer in closed form. The small
        // slope limit is the horizontal optical path at the eye altitude.
        float marine = marineLayer();
        float invDepth = mix(.00085, .0034, marine);
        float end = min(contact, 55000.);
        float a = max(0., frame.eye.y) * invDepth;
        float curvature = end * (.5 * frame.world.y) * (1. - ray.y * ray.y);
        float b = max(0., frame.eye.y + end * (ray.y + curvature)) * invDepth;
        float mass = end * (abs(b - a) < .001 ? exp(-a) : (exp(-a) - exp(-b)) / (b - a));
        float wet = weatherRain();
        float haze = mass * .001 * fog * strength * (1. - .45 * wet);
        float deck = smoothstep(.53,.90,frame.weather.x);
        vec3 mist = surfaceSky(.0)*vec3(1.33,1.13,1.);
        mist += beamLight(.25) * (.22*(1.-deck));
        // The rain column scatters illumination from the entire visible
        // vault. The irradiance at a shaded wall already includes a wet
        // deck discount and cannot be used a second time at the horizon.
        float diffuse = dot(skyAt(frame.sun.y),vec3(.2126,.7152,.0722));
        vec3 rainy = vec3(.88,.972,1.08) * (diffuse * (.83-.28*wet));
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
            float residual = haze * (1. - .985 * marine);
            vec2 bank = fogBank(ray, contact, .0021 * fog * marine * strength);
            haze = residual + bank.x;
            float weight = bank.x / max(.001, haze);
            float forward = max(0., dot(ray, frame.sun.xyz));
            mist = mix(mist, skyAt(frame.sun.y) * vec3(1.04, .99, 1.02) +
                       beamLight(.16) * (.090 + .12 * pow(forward, 7.)), marine);
            mist *= mix(1., bank.y, weight);
        }
        if (frame.sun.y < .08) {
            float urban = textureLod(earthPhoto, frame.globe.zw, 1.).a;
            mist += urban * vec3(.034, .017, .012) * (1. - smoothstep(-.15, .08, frame.sun.y));
        }
        float transmission = exp(-haze);
        surfaceFraction *= transmission;
        light = mix(mist, light, transmission);
    }
    light = precipitation(light, ray, limit, contact);
    surfaceFraction = clamp(surfaceFraction * original / max(.00001, dot(light, photopic)), 0., 1.);
    return light;
}
#endif
