#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "pages.glsl"
#include "bay.glsl"
layout(constant_id = 2) const bool temporalTerrain = false;

layout(location = 0) in vec3 worldPosition;
layout(location = 1) flat in float lodLevel;
layout(location = 2) in vec2 localOffset;
layout(location = 3) in vec2 geoDelta;
layout(set = 0, binding = 1) uniform sampler2D heights;
layout(set = 0, binding = 2) uniform sampler2D satellite;
layout(set = 0, binding = 4) uniform sampler2D detailHeight;
layout(set = 0, binding = 5) uniform sampler2D detailPhoto;
layout(location = 0) out vec4 color;

float heightAt(sampler2D dem, vec2 uv, float lod) {
    return textureLod(dem, uv, lod).r * 65535.0;
}

float detailWeight(vec2 p) {
    return swissWeight(p, length(p - frame.eye.xz));
}

// Take derivatives at each source's own scale before blending. A transition
// between satellite passes cannot introduce a false cliff in the lighting.
const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
struct Maps {
    float height;
    vec2 gradient;
    float convexity;
    float ridge;
    vec3 photo;
    float low;
};

Maps readMaps(sampler2D dem, sampler2D photo, float extent, vec2 dx, vec2 dy, float footprint) {
    vec2 uv = worldPosition.xz / extent + 0.5;
    float cell = extent / frame.world.z;
    float lod = max(0.0, log2(max(footprint / cell, 1e-4)) - 0.35);
    float stepM = cell * exp2(lod) * 0.65;
    vec2 offset = vec2(stepM / extent, 0.0);
    float w = heightAt(dem, uv - offset, lod);
    float e = heightAt(dem, uv + offset, lod);
    float n = heightAt(dem, uv - offset.yx, lod);
    float s = heightAt(dem, uv + offset.yx, lod);
    Maps data;
    data.height = heightAt(dem, uv, lod);
    data.gradient = vec2(e - w, s - n) / (2.0 * stepM);
    data.convexity = (data.height - (w + e + n + s) * 0.25) / stepM;
    data.ridge = (data.height - heightAt(dem, uv, lod + 2.45)) / (8.0 * stepM);
    data.photo = textureGrad(photo, uv, dx / extent, dy / extent).rgb;
    data.low = dot(textureLod(photo, uv, lod + 2.0).rgb, luma);
    return data;
}

Maps sampleTerrain(vec2 dx, vec2 dy, float footprint, float fine) {
    if (fine <= 0.0)
        return readMaps(heights, satellite, frame.world.x, dx, dy, footprint);
    Maps inner = readMaps(detailHeight, detailPhoto, frame.eye.w, dx, dy, footprint);
    if (fine >= 1.0)
        return inner;
    Maps data = readMaps(heights, satellite, frame.world.x, dx, dy, footprint);
    data.height = mix(data.height, inner.height, fine);
    data.gradient = mix(data.gradient, inner.gradient, fine);
    data.convexity = mix(data.convexity, inner.convexity, fine);
    data.ridge = mix(data.ridge, inner.ridge, fine);
    data.photo = mix(data.photo, inner.photo, fine);
    data.low = mix(data.low, inner.low, fine);
    return data;
}

// Progressively wider DEM samples give crags and valley walls a soft cast
// shadow. The first three samples cover nearby Swiss relief if available.
// The long ray always continues onto the regional map beyond the inner tile.
float sunlightVisibility(float h, float fine, float footprint) {
    vec3 sun = frame.sun.xyz;
    float horizontal = max(length(sun.xz), 1e-3);
    vec2 direction = sun.xz / horizontal;
    float gradient = sun.y / horizontal;
    float occlusion = 0.0;
    float cell = frame.world.x / frame.world.z;
    float r = max(cell, footprint) * 1.8;
    if (fine > 0.0 && footprint < 40.0) {
        for (int i = 0; i < 3; ++i) {
            float nearM = 9.0 * float(1 << i);
            vec2 p = worldPosition.xz + nearM * direction;
            float top = heightAt(detailHeight, p / frame.eye.w + 0.5, 0.0);
            float block = smoothstep(0.4, 4.5, top - h - nearM * gradient);
            occlusion = max(occlusion, block * fine * (1.0 - smoothstep(9.0, 40.0, footprint)));
        }
    }
    for (int i = 0; i < 9; ++i) {
        float mip = max(0.0, log2(r / (cell * 8.0)));
        vec2 p = worldPosition.xz + r * direction;
        float top = heightAt(heights, p / frame.world.x + 0.5, mip);
        if (fine > 0.0 && r < 500.0) {
            float nearMip = max(0.0, log2(r / 48.0));
            float local = heightAt(detailHeight, p / frame.eye.w + 0.5, nearMip);
            top = mix(top, local, detailWeight(p) * (1.0 - smoothstep(150.0, 500.0, r)));
        }
        float rise = top - h - r * (gradient + r * frame.world.y * 0.5);
        float blur = cell * 0.32 + r * 0.026;
        float weight = 1.0 - smoothstep(6000.0, 16000.0, r);
        occlusion = max(occlusion, weight * smoothstep(0.0, 2.0 * blur, rise));
        r *= 1.96;
    }
    return 1.0 - occlusion;
}

vec3 surfaceRadiance(Maps data, float footprint, float fineWeight, vec3 ray) {
    float h = data.height;
    vec2 gradient = data.gradient;
    vec3 normal = normalize(vec3(-gradient.x, 1.0, -gradient.y));
    vec3 photo = data.photo;
    // Reduce the photograph's baked contrast while preserving moraine detail.
    float lum = dot(photo, luma);
    float low = data.low;
    float detail = (lum - low) / (0.024 + lum + low);
    float cliff = 1.0 - smoothstep(0.45, 0.82, normal.y);
    float lake = (1.0 - smoothstep(0.003, 0.033, length(gradient))) *
                 smoothstep(0.012, 0.037, photo.b - photo.r) * (1.0 - smoothstep(0.10, 0.24, lum));
    float snow = smoothstep(0.32, 0.80, lum);
    float frozen = smoothstep(2700.0, 3650.0, h) * smoothstep(0.59, 0.91, normal.y);
    snow = max(snow, frozen * smoothstep(0.08, 0.52, lum));
    vec3 rock = vec3(0.195, 0.174, 0.153);
    vec3 base = 0.50 * photo + 0.38 * sqrt(photo);
    base += mix(vec3(0.011, 0.013, 0.006), 0.18 * rock, smoothstep(1700.0, 2500.0, h));
    base = mix(base, rock, cliff * 0.29);
    base = mix(base, vec3(0.84, 0.88, 0.91), snow * 0.52);
    base *= 1.0 + detail * (0.62 - 0.3 * snow);
    if (frame.world.w == 2.0) {
        lake = 0.0;
        snow = frozen;
        base = mix(vec3(0.095, 0.15, 0.068), rock, max(cliff, smoothstep(1800.0, 2400.0, h)));
        base = mix(base, vec3(0.82, 0.86, 0.90), snow);
    }

    if (footprint < 60.0) {
        // Analytic slopes preserve the direction of the lighting on fine
        // fractures. Near-vertical faces show their bedding in elevation.
        const mat2 turn = mat2(0.8, -0.6, 0.6, 0.8);
        vec2 p = worldPosition.xz;
        vec2 strata = vec2(dot(p, vec2(0.91, -0.42)), h + dot(p, vec2(0.13, -0.17)));
        vec3 broad = lattice(turn * p / 24.0) * (1.0 - smoothstep(9.0, 32.0, footprint));
        vec3 bands = lattice(strata / vec2(55.0, 24.0) + 0.7 * broad.x) * cliff *
                     (1.0 - smoothstep(15.0, 60.0, footprint));
        vec3 fine = lattice((p + h * vec2(-0.31, 0.21)) / 7.0) * (1.0 - smoothstep(2.0, 9.0, footprint));
        vec3 grit =
            lattice((turn * p - h * vec2(0.22, 0.34)) / 1.6) * (1.0 - smoothstep(0.5, 1.8, footprint));
        float rough = (0.35 + 0.38 * cliff) * (1.0 - 0.64 * snow) * (1.0 - lake);
        rough *= 1.0 - 0.60 * fineWeight;
        float reliefValue = 0.62 * bands.x + broad.x + 0.8 * fine.x + 0.65 * grit.x;
        vec2 slope = 0.42 * bands.yz + fine.yz + transpose(turn) * (broad.yz + 0.8 * grit.yz);
        base *= clamp(1.0 + rough * reliefValue, 0.48, 1.53);
        vec3 fractured = normalize(normal + rough * vec3(slope.x, 0.38 * bands.z, slope.y) * 0.32);
        float exposed = snow * (1.0 - smoothstep(0.40, 0.82, fractured.y));
        base = mix(base, rock, exposed * 0.68);
        normal = fractured;
    }

    float cosine = max(0.0, dot(normal, frame.sun.xyz));
    float visibility = 0.0;
    if (cosine > 0.0 && frame.sun.y > 0.0) {
        visibility = sunlightVisibility(h, fineWeight, footprint);
    }
    float ao = clamp(0.91 + 1.25 * data.convexity + 0.53 * data.ridge, 0.41, 1.26);
    vec3 sky = skylight() * vec3(1.48, 1.21, 1.0) * ao * (0.37 + 0.63 * normal.y);
    vec3 sun = sunlight(h * 0.001) * visibility;
    vec3 radiance = base * (sky + sun * cosine);
    if (lake > 0.0) {
        float grazing = pow(1.0 - clamp(-ray.y, 0.0, 1.0), 5.0);
        vec3 reflected = reflect(ray, normal);
        float highlight = pow(clamp(dot(reflected, frame.sun.xyz), 0.0, 1.0), 280.0);
        vec3 water = mix(photo * 0.76 + vec3(0.003, 0.015, 0.018), sky, 0.15 + 0.65 * grazing);
        radiance = mix(radiance, water + sun * highlight * 2.5, lake);
    }
    return radiance;
}

// Different zoom levels can coexist within a draw. Fade missing neighbours
// to their parents. Everything beyond the tile pyramid uses the same global
// imagery that fills the visible disc from space.
float tileHeight(PageSample page, vec2 offset) {
    vec3 uv = page.uv + vec3(offset / 256., 0.);
    return textureLod(pageHeight, uv, 0.).r * 65535.;
}
// Three projections in Earth-fixed metres. The texture repeats every
// 512 metres, a divisor of the camera origin period. Detail stays fixed to
// the rocks through tile replacements, origin shifts and the date line.
layout(set = 0, binding = 11) uniform sampler2D rockMap;
void fineRelief(inout vec3 albedo, inout vec3 slope, vec3 normal, float weight, float footprint) {
    if (footprint >= 39. || weight <= .001)
        return;
    vec2 longitude = frame.stream.xz;
    vec3 east = vec3(-longitude.y, longitude.x, 0.);
    vec3 up = vec3(longitude * frame.globe.x, frame.globe.y);
    vec3 south = vec3(longitude * frame.globe.y, -frame.globe.x);
    mat3 axes = mat3(east, up, south);
    float dip = dot(localOffset, localOffset) * frame.world.y / (1. + normal.y);
    vec3 point = frame.surfaceOrigin.xyz +
                 axes * (vec3(localOffset.x, -dip, localOffset.y) + normal * worldPosition.y);
    vec3 uv = point / 512.;
    float lod = log2(max(1., footprint));
    vec3 plane = axes * slope;
    vec3 w = plane * plane;
    vec3 x = (textureLod(rockMap, uv.yz, lod).rgb * 2. - 1.) * w.x;
    vec3 y = (textureLod(rockMap, uv.zx, lod).rgb * 2. - 1.) * w.y;
    vec3 z = (textureLod(rockMap, uv.xy, lod).rgb * 2. - 1.) * w.z;
    vec3 gradient = vec3(y.b + z.g, z.b + x.g, x.b + y.g);
    float strength = weight * (1. - smoothstep(16., 39., footprint));
    albedo *= 1. + strength * (x.r + y.r + z.r) * .42;
    slope = normalize(slope + strength * .31 * (transpose(axes) * gradient));
}
// Blend the source samples before evaluating lighting. A pixel on a fading
// tile edge pays for one material evaluation regardless of its parent count.
void samplePage(PageSample page, float weight, inout vec3 photo, inout vec4 relief) {
    photo += weight * textureLod(pagePhoto, page.uv, 0.).rgb;
    float h = tileHeight(page, vec2(0.));
    float e = tileHeight(page, vec2(1., 0.)), w = tileHeight(page, vec2(-1., 0.));
    float n = tileHeight(page, vec2(0., -1.)), s = tileHeight(page, vec2(0., 1.));
    vec2 gradient = vec2(e - w, s - n) / max(2., 2. * page.scale);
    float ridge = (h - (e + w + n + s) * .25) / max(1., page.scale);
    relief += weight * vec4(h, gradient, ridge);
}
vec3 shadePages(vec3 photo, vec4 relief, vec3 normal, vec3 ray, float footprint) {
    float h = relief.x;
    vec2 gradient = relief.yz;
    float ridge = relief.w;
    vec3 slope = normalize(normal - vec3(gradient.x, 0., gradient.y));
    float snow = smoothstep(.35, .82, dot(photo, luma));
    vec3 albedo = .54 * photo + .35 * sqrt(photo) + vec3(.008, .012, .004);
    albedo = mix(albedo, vec3(.78, .84, .92), .4 * snow);
    float water = (1. - smoothstep(.0005, .028, length(gradient))) *
                  max(ocean(photo, h),
                      smoothstep(.006, .055, photo.b - photo.r) * (1. - smoothstep(.07, .19, photo.g)));
    if (frame.world.w == 2.) {
        albedo = mix(vec3(.08, .16, .06), vec3(.69, .78, .87), smoothstep(1300., 3600., h));
    }
    float rock = smoothstep(.045, .55, length(gradient)) * (1. - water) * (1. - .60 * snow);
    fineRelief(albedo, slope, normal, rock, footprint);
    float solar = dot(normal, frame.sun.xyz);
    float cosine = max(0., dot(slope, frame.sun.xyz));
    vec3 sky = skyAt(solar) * vec3(1.38, 1.22, 1.) * (.65 + .35 * slope.y);
    vec3 direct = sunlightAt(h * .001, solar);
    vec3 color = albedo * (sky + direct * cosine) * clamp(1. + 1.22 * ridge, .54, 1.32);
    if (water > 0.) {
        float glare = pow(max(0., dot(reflect(ray, normal), frame.sun.xyz)), 160.);
        vec3 lake = mix(blueWater(photo), sky, .06 + .52 * pow(1. - abs(dot(normal, ray)), 4.));
        color = mix(color, lake * (.08 + .92 * smoothstep(-.06, .21, solar)) + direct * glare * .63, water);
    }
    return color;
}
vec3 outsideAlps(vec2 angle, vec3 normal, vec3 ray, float footprint, float distanceM, out float zoom) {
    vec3 result = vec3(0.);
    float parent = 1.;
    zoom = 0.;
    if (frame.stream.y > 0. && poleFade(angle) > 0.) {
        vec2 mt = mercatorOffset(angle);
        vec3 photo = vec3(0.);
        vec4 relief = vec4(0.);
        float target = pageLimit(angle, max(footprint * .67, distanceM / 1750.));
        for (int z = min(13, int(ceil(target))); z >= 6 && parent > .0001; --z) {
            PageSample page;
            if (!lookup(mt, z, target, page))
                continue;
            float alpha = page.weight * poleFade(angle);
            samplePage(page, parent * alpha, photo, relief);
            zoom += parent * alpha * float(z);
            parent *= 1. - alpha;
        }
        float weight = 1. - parent;
        if (weight > .0001)
            result = weight * shadePages(photo / weight, relief / weight, normal, ray, footprint);
    }
    float night = 1. - smoothstep(-.2, .03, dot(normal, frame.sun.xyz));
    if (night > 0. && parent < 1.) {
        result += (1. - parent) * nightGlow(textureLod(earthPhoto, mapUV(angle), 0.).a,
                                            dot(normal, frame.sun.xyz), mapUV(angle), distanceM);
    }
    if (parent > .0001)
        result += parent * worldSurface(normal, ray, distanceM, false);
    return result;
}

void main() {
    vec2 dx = dFdx(localOffset), dy = dFdy(localOffset);
    vec2 mapDx = dFdx(worldPosition.xz), mapDy = dFdy(worldPosition.xz);
    float footprint = max(length(dx), length(dy));
    vec3 ray = viewRay();
    float away = length(localOffset);
    float reach = terrainReach();
    float mesh =
        (1. - smoothstep(.70 * reach, reach, away)) * (1. - smoothstep(170000., 420000., frame.eye.y));
    // Tag analytic background in the intermediate alpha channel. This keeps
    // the rasterizer's early depth rejection available even for these patches.
    if (mesh <= 0.) {
        color = displayColor(background(ray));
        if (temporalTerrain)
            color.a = 0.;
        return;
    }
    vec3 normal = groundNormal(localOffset);
    vec2 angle = frame.globe.x < .2 ? angularDelta(normal) : geoDelta;
    float local = alpsWeight(worldPosition.xz);
    float fine = swissWeight(worldPosition.xz, away);
    float rangeM = length(vec2(away, worldPosition.y - frame.eye.y));
    vec3 surface = vec3(0.);
    float zoom = 0.;
    vec2 bay = bayPosition(angle);
    float city = bayWeight(bay);
    vec2 bayDx = dFdx(bay), bayDy = dFdy(bay);
    if (local < 1. && city < 1.)
        surface = outsideAlps(angle, normal, ray, footprint, rangeM, zoom);
    if (city > 0.) {
        vec3 localBay = bayRadiance(bay, worldPosition.y, ray, rangeM, footprint, bayDx, bayDy);
        surface = mix(surface, localBay, city);
        zoom = mix(zoom, 16., city);
    }
    if (local > 0.) {
        Maps data = sampleTerrain(mapDx, mapDy, footprint, fine);
        vec3 alps = surfaceRadiance(data, footprint, fine, ray);
        if (frame.sun.y < .04)
            alps += nightGlow(textureLod(earthPhoto, mapUV(angle), 0.).a, frame.sun.y, mapUV(angle), rangeM);
        surface = mix(surface, alps, local);
        zoom = mix(zoom, 13. + 2. * fine, local);
    }
    if (frame.shadow.w > 0. && frame.site.w > 1. && rangeM < 6800.) {
        vec2 chart = frame.site.xy + angle * vec2(frame.site.z, 6371000.);
        float lit = visibility(vec3(chart.x, worldPosition.y, chart.y), vec3(0., 1., 0.));
        surface *= mix(.44, 1., lit);
    }
    surface = cloudDeck(surface, ray, normal, rangeM);
    vec3 result = aerialPerspective(surface, ray, rangeM * .001, worldPosition.y * .001);
    // Above the troposphere almost all of the optical depth is at the ground
    // end of the path. Integrate the exponential profile there analytically.
    if (frame.eye.y > 18000.) {
        float cosine = max(.065, -dot(normal, ray));
        vec2 column = exp(-invScale * (worldPosition.y * .001)) / (invScale * cosine);
        vec3 high = airAt(surface, ray, column, 2., dot(normal, frame.sun.xyz));
        result = mix(result, high, smoothstep(18000., 64000., frame.eye.y));
    }
    if (frame.world.w == 1. || frame.world.w == 3.) {
        float level = frame.world.w == 1. ? lodLevel : zoom;
        vec3 tint = .5 + .5 * cos(vec3(0., 2.1, 4.2) + 2.4 * level);
        result = mix(result, .44 * tint, .54);
    }
    if (mesh < 1.)
        result = mix(background(ray), result, mesh);
    color = displayColor(result);
}
