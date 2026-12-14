#ifndef FROG_ALPINE
#define FROG_ALPINE

// A slope probe must be able to cross a streamed page boundary. Until
// its neighbour arrives, continue the local slope instead of clamping.
float nextHeight(ivec2 key, int z, vec2 uv, float fallback) {
    key.x &= (1 << z) - 1;
    uvec4 row = pages[(z - 6) * 64 + (key.y & 7) * 8 + (key.x & 7)];
    if (row.z == 0u || any(notEqual(uvec2(key), row.xy)))
        return fallback;
    vec3 other = vec3(fract(uv), float((row.z & 255u) - 1u));
    float actual = max(0.,elevationCode(textureLod(pageHeight,other,0.).r,(row.z & 131072u)!=0u));
    float weight = float((row.z >> 8u) & 255u) / 255.;
    if ((row.z & 65536u) != 0u)
        weight *= textureLod(pagePhoto,other,0.).a;
    return mix(fallback, actual, weight);
}

// The same four height samples give the lighting gradient and the
// curvature across the slope. Probe at the scale of a snow chute to
// separate the gullies from the exposed ribs alongside them.
void mountainSlope(PageSample page, vec2 mt, float h, out vec2 gradient, out float ridge) {
    float t = smoothstep(1320., 2070., h) * (1. - smoothstep(42., 86., page.scale));
    float radius = mix(1., clamp(96. / page.scale, 1., 24.), t);
    float extent = max(1., radius * page.scale);
    vec2 axis = vec2(radius, 0.);
    vec2 low = vec2(tileHeight(page, -axis), tileHeight(page, -axis.yx));
    vec2 high = vec2(tileHeight(page, axis), tileHeight(page, axis.yx));
    vec2 uv = page.uv.xy;
    bvec2 edge = lessThan(min(uv, 1. - uv), vec2(radius / 256.));
    if (any(edge)) {
        int z = int(page.level);
        float scale = exp2(page.level - 13.);
        vec2 at = frame.mercator.xy * scale;
        ivec2 key = ivec2(floor(at)) + ivec2(floor(fract(at) + mt * scale));
        bvec2 left = lessThan(uv, vec2(.5));
        vec2 outer = mix(high, low, left);
        vec2 other = mix(low, high, left);
        vec2 side = sign(uv - .5);
        if (edge.x)
            outer.x = nextHeight(key + ivec2(side.x, 0), z, uv + side.x * axis / 256., 2. * h - other.x);
        if (edge.y)
            outer.y = nextHeight(key + ivec2(0, side.y), z, uv + side.y * axis.yx / 256., 2. * h - other.y);
        low = mix(other, outer, left);
        high = mix(outer, other, left);
    }
    gradient = (high - low) / (2. * extent);
    vec2 bends = (h - .5 * (high + low)) / extent;
    vec2 crossSlope = gradient.yx * gradient.yx + .001;
    crossSlope /= crossSlope.x + crossSlope.y;
    float across = dot(bends, crossSlope) / dot(crossSlope, crossSlope);
    ridge = mix(.5 * (bends.x + bends.y), clamp(across, -.25, .25), t);
}

#include "alpine_snow.glsl"

// Remove haze from forest and snowfields in the global summer
// imagery without repainting lowland or urban materials.
vec3 mountainAlbedo(vec3 photo, float h, float pack, inout float snow, out float barren) {
    vec3 albedo = .54 * photo + .35 * sqrt(photo) + vec3(.008, .012, .004);
    barren = 0.;
    if (h < 825.)
        return mix(albedo, vec3(.78, .84, .92), .58 * snow);
    float elevated = smoothstep(825., 1460., h);
    float canopy = smoothstep(.001, .075, greenIndex(photo));
    float high = smoothstep(1240., 2750., h);
    barren = high * (1. - canopy);
    // Sunlit haze baked into summer forest photographs can read as
    // snow. A positive foliage signal survives even in these areas.
    float wood = canopy * elevated * (1. - smoothstep(2270., 3060., h));
    snow = max(snow * (1. - wood), pack);
    float tone = dot(albedo, luma);
    float timber = 1. - smoothstep(2140., 2640., h);
    float mist = wood * smoothstep(.077, .265, tone) * timber;
    albedo = mix(albedo, vec3(.035, .053, .030) * (1.34 + .3 * tone), .98 * mist);
    float winter = frame.season.y * (1. - smoothstep(-13., 12., frame.season.z * sign(frame.globe.y)));
    vec3 dormant = dot(albedo, luma) * vec3(.77, .83, .93);
    albedo = mix(albedo, dormant, winter * wood);
    albedo = mix(albedo, vec3(.086, .080, .073), .34 * barren);
    return mix(albedo, vec3(.78, .84, .92), .58 * snow + .21 * pack);
}

// Cubic B-spline value, gradient and curvature from the same 4x4
// support. Hardware R16 interpolation can round before differentiation.
// Four gathers retain sub-metre precision without negative height lobes.
void splineWeights(float t, out vec4 w, out vec4 d, out vec4 dd) {
    float u = 1. - t;
    w = vec4(u*u*u, 4. - 6. * t*t + 3. * t*t*t, 4. - 6. * u*u + 3. * u*u*u, t*t*t) / 6.;
    d = vec4(-.5 * u*u, 1.5 * t*t - 2. * t, 2. * u - 1.5 * u*u, .5 * t*t);
    dd = vec4(u, 3. * t - 2., 3. * u - 2., t);
}
vec4 splineHeight(sampler2D dem, vec2 uv, float cell) {
    vec2 q = uv * frame.world.z - .5;
    vec2 at = floor(q) / frame.world.z;
    vec4 a = textureGatherOffset(dem, at, ivec2(0, 0));
    vec4 b = textureGatherOffset(dem, at, ivec2(2, 0));
    vec4 c = textureGatherOffset(dem, at, ivec2(0, 2));
    vec4 d = textureGatherOffset(dem, at, ivec2(2, 2));
    mat4 block = mat4(vec4(a.wz, b.wz), vec4(a.xy, b.xy), vec4(c.wz, d.wz), vec4(c.xy, d.xy));
    vec4 x, dx, ddx, y, dy, ddy;
    splineWeights(fract(q.x), x, dx, ddx);
    splineWeights(fract(q.y), y, dy, ddy);
    vec4 col = block * y, row = x * block;
    vec2 slope = vec2(dot(col, dx), dot(row, dy)) / cell;
    float bend = -.18 * (dot(col, ddx) + dot(row, ddy)) / cell;
    return 65535. * vec4(dot(col, x), slope, bend);
}

Maps readMaps(sampler2D dem, sampler2D photo, float extent, vec2 dx, vec2 dy, float footprint,
              float smoothWeight) {
    vec2 uv = worldPosition.xz / extent + 0.5;
    float cell = extent / frame.world.z;
    float lod = max(0.0, log2(max(footprint / cell, 1e-4)) - 0.35);
    float stepM = cell * exp2(lod) * 0.65;
    // Keep derivatives continuous across the fine, metre-quantised
    // Swiss samples. Farther away the existing mips perform the smoothing.
    vec4 terrain = vec4(0.);
    if (smoothWeight > 0.)
        terrain = splineHeight(dem, uv, cell);
    if (smoothWeight < 1.) {
        vec2 offset = vec2(stepM / extent, 0.);
        float w = heightAt(dem, uv - offset, lod);
        float e = heightAt(dem, uv + offset, lod);
        float n = heightAt(dem, uv - offset.yx, lod);
        float s = heightAt(dem, uv + offset.yx, lod);
        float h = heightAt(dem, uv, lod);
        vec2 slope = vec2(e - w, s - n) / (2. * stepM);
        float bend = (h - (w + e + n + s) * .25) / stepM;
        terrain = mix(vec4(h, slope, bend), terrain, smoothWeight);
    }
    Maps data;
    data.height = terrain.x;
    data.gradient = terrain.yz;
    data.convexity = terrain.w;
    data.ridge = (data.height - heightAt(dem, uv, lod + 2.45)) / (8.0 * stepM);
    data.photo = textureGrad(photo, uv, dx / extent, dy / extent).rgb;
    data.low = dot(textureLod(photo, uv, lod + 2.0).rgb, luma);
    return data;
}

Maps sampleTerrain(vec2 dx, vec2 dy, float footprint, float fine) {
    Maps data;
    if (fine < 1.)
        data = readMaps(heights, satellite, frame.world.x, dx, dy, footprint, 0.);
    if (fine <= 0.)
        return data;
    float near = 1. - smoothstep(1.42, 3.3, footprint);
    Maps inner = readMaps(detailHeight, detailPhoto, frame.eye.w, dx, dy, footprint, near);
    if (fine >= 1.)
        return inner;
    data.height = mix(data.height, inner.height, fine);
    data.gradient = mix(data.gradient, inner.gradient, fine);
    data.convexity = mix(data.convexity, inner.convexity, fine);
    data.ridge = mix(data.ridge, inner.ridge, fine);
    data.photo = mix(data.photo, inner.photo, fine);
    data.low = mix(data.low, inner.low, fine);
    return data;
}

// Project weathered rock bands across the wall itself. The DEM image is
// a poor projection for a near-vertical face. Displace bedding lines
// with the same broad grain that breaks up the plateau.
vec4 bedrock(vec3 p, float span, float cliff) {
    if (span >= 82.)
        return vec4(0.);
    vec2 pos = p.xz + p.y * vec2(.26, -.47);
    vec3 grain = textureLod(rockMap, pos / 1792., log2(max(1., span * .27))).rgb * 2. - 1.;
    vec4 broad = vec4(grain.y, 0., grain.z, grain.x);
    if (cliff > 0.) {
        vec2 face = vec2(dot(p.xz, vec2(.86, -.51)), dot(p, vec3(.09, 1., -.08)));
        vec2 uv = face / vec2(2480., 362.) + .010 * broad.w;
        vec3 bed = textureLod(rockMap, uv, log2(max(1., span * 1.07))).rgb * 2. - 1.;
        broad += vec4(.28 * bed.y, bed.z, -.28 * bed.y, .98 * bed.x) * cliff;
    }
    return broad * (1. - smoothstep(32., 82., span));
}

// Relief and reflectance of a broken scree slope. Keep the
// three projections independent of view and terrain LOD.
vec3 talus(vec2 uv, float lod) {
    float pigment = textureLod(sampler2DArray(scans, repeatLinear), vec3(uv, float(2*fellScan)), lod).g;
    vec2 slope = textureLod(sampler2DArray(scans, repeatLinear), vec3(uv, float(2*fellScan+1)), lod).rg;
    return vec3((pigment - .315) * 5.8, slope * 2. - 1.);
}
vec4 mountainDetail(vec3 p, vec3 plane, float span) {
    if (span >= 34. || !hasScans() || p.y < 960.)
        return vec4(0.);
    vec3 w = plane * plane;
    float lod = log2(max(1., .595 * span));
    vec3 top = talus((p.xz + p.y * vec2(.32,-.14)) / 533., lod + .59) * w.y;
    vec3 side = vec3(0.), face = vec3(0.);
    // The near-flat projection already supplies over 98% of the
    // signal on the glacier. Skip four redundant fetches there.
    if (w.y < .988) {
        side = talus(p.zy / vec2(1762., -906.), lod) * w.x;
        face = talus(p.xy / vec2(1924., -932.), lod) * w.z;
    }
    vec3 slope = vec3(top.y + face.y, side.z + face.z, side.y - top.z);
    return vec4(slope, top.x + side.x + face.x) * (1. - smoothstep(17., 34., span));
}

// Thin dark gaps in the ice and rough, bright lips at either side.
// Project the ridges across the slope and break them up in steeper ice.
// Fade the unresolved fissures independently of the wide moraine bands.
float iceRelief(vec3 p, vec3 plane, float pixel, float span, float warp) {
    float width = min(span, 1.75 * pixel);
    if (width > 13.)
        return 1.;
    float lod = log2(max(1., 1.63 * width));
    vec2 uv = p.xz + p.y * vec2(.11, -.19);
    vec2 side = vec2(.86 * uv.x - .51 * uv.y, .51 * uv.x + .86 * uv.y);
    vec3 b = textureLod(rockMap, side / vec2(849., 227.) + .012 * warp, lod).rgb * 2. - 1.;
    float steep = 1. - smoothstep(.944, .999, plane.y);
    float seam = 1. - smoothstep(.010, .100, abs(b.x + .14 * warp));
    float value = .42 * b.z + .39 * b.y - (.51 + .26 * steep) * seam;
    return clamp(1. + (1. - smoothstep(4., 13., width)) * value, .33, 1.48);
}

vec3 surfaceRadiance(Maps data, float footprint, float span, float pixel, float fine, float beam,
                     out float lake, out float pack) {
    float h = data.height;
    vec2 gradient = data.gradient;
    vec3 plane = normalize(vec3(-gradient.x, 1., -gradient.y));
    float cliff = 1. - smoothstep(.43, .80, plane.y);
    vec4 grain = bedrock(worldPosition, span, cliff);
    vec4 grit = mountainDetail(worldPosition, plane, min(span, 2.8 * pixel)) * smoothstep(960., 1660., h);
    float relief = clamp(.35 * data.convexity + .59 * data.ridge + .18 * grain.w + .26 * grit.w, -.65, .65);
    // Average unresolved drift pockets across the projected footprint.
    relief *= 1. - .53 * smoothstep(1.2, 6.4, pixel);
    vec3 photo = data.photo;
    float lum = dot(photo, luma);
    float detail = (lum - data.low) / (.033 + lum + data.low);
    float cold = (photo.b - photo.r) / (.045 + lum);
    lake = (1. - smoothstep(.004, .052, length(gradient))) * smoothstep(.007, .036, photo.b - photo.r) *
           (1. - smoothstep(.33, .49, lum)) * (1. - smoothstep(1700., 2300., h));

    // The survey includes sun and sky shadows. Recover a much narrower
    // reflectance interval for limestone, then use the actual sun below.
    float green = smoothstep(.013, .124, greenIndex(photo)) *
                  smoothstep(-.207, .023, (photo.g - photo.r) / (.024 + lum));
    float exposed = smoothstep(1840., 2300., h);
    float meadow = green * (1. - smoothstep(2200., 2560., h)) * smoothstep(.56, .82, plane.y);
    meadow *= 1. - smoothstep(.095, .232, data.low);
    float rock = max(cliff, exposed * (1. - .91 * meadow));
    float debris = 1. - smoothstep(2330., 2840., h);
    float stone = (.063 + .058 * sqrt(lum) + .013 * lum) * (1. - .41 * debris * (1. - cliff));
    vec3 limestone = stone * vec3(1.115, .980, .797);
    limestone *= clamp(1. + detail * 1.16 + .45 * grain.w + 1.14 * grit.w, .26, 1.90);
    vec3 valley = .34 * photo + .257 * sqrt(photo) + vec3(.009, .011, .006);
    float pasture = meadow * smoothstep(1320., 1930., h);
    valley *= mix(vec3(1.), vec3(1.14, 1.05, .35), pasture);
    valley *= mix(vec3(1.), vec3(1.02, .93, .93), green * (1. - pasture));
    float flecks = .17 * grain.w + .49 * grit.w;
    valley *= clamp(1. + 1.33 * detail + (1. - .71 * pasture) * flecks, .28, 1.93);
    valley *= mix(1., clamp(.64 + 6.1 * data.low, .63, 1.45), pasture);
    vec3 base = mix(valley, limestone, rock);

    // Cool ice and moraine lanes coexist at one altitude. Use the observed
    // colour and luminance to retain dark debris in the lower glacier.
    float pale = smoothstep(-.20, .06, cold);
    float ice = smoothstep(1770., 2160., h) * smoothstep(.70, .969, plane.y) * pale;
    ice *= 1. - smoothstep(.063, .202, data.ridge + .51 * data.convexity);
    float cleanIce = smoothstep(.116, .62, lum + .10 * detail);
    vec3 glacier = mix(vec3(.041, .042, .044), vec3(.285, .294, .313), cleanIce);
    glacier *= clamp(1. + 1.11 * detail + .07 * grain.w + .28 * grit.w, .31, 1.61);
    float hold = smoothstep(.46, .91, plane.y - .52 * relief);
    float firn = smoothstep(2530., 3440., h) * hold;
    float bright = smoothstep(.37, .69, lum + .13 * detail);
    float snow = max(firn * bright * (.26 + .74 * pale), seasonalSnow(h, plane, vec3(0.,1.,0.), relief));
    snow *= 1. - lake;
    if (ice * (1. - snow) > .02)
        glacier *= iceRelief(worldPosition, plane, pixel, span, grain.w);
    base = mix(base, glacier, ice);
    if (frame.world.w == 2.) {
        lake = 0.;
        snow = firn;
        base = mix(vec3(.095,.15,.068), vec3(.18,.16,.14), rock);
    }
    pack = snow;
    vec3 powder = vec3(.744, .804, .870) * (1. + .14 * detail + .038 * grain.w + .059 * grit.w);
    base = mix(base, powder, snow);
    float intact = (1. - .79 * snow) * (1. - lake) * (1. - .32 * ice);
    float rough = mix(.044, .212, rock) * intact;
    vec3 slope = grain.xyz + 3.8 * grit.xyz;
    // Wind texture and blue fissures resolve within a few hundred
    // metres. Filter with the projected footprint before fading out.
    float crust = max(ice, snow) * (1. - smoothstep(.085, .57, pixel));
    if (crust > .0) {
        vec2 wind = worldPosition.xz + h * vec2(.09, -.11);
        vec2 uv = mat2(.8,.6,-.6,.8) * wind / vec2(26., 11.) + .014 * grit.w;
        vec3 frost = textureLod(rockMap, uv, log2(max(1., 29. * min(span, 2. * pixel)))).rgb * 2. - 1.;
        rough = max(rough, .067 * crust);
        float split = 1. - smoothstep(.015, .184, abs(frost.x + .37 * grit.w));
        base *= 1. - vec3(.38, .34, .31) * (ice * (1. - snow) * split * crust);
        slope.xz += frost.yz * (2.4 * crust);
        base *= 1. + (.35 - .11 * snow) * frost.x * crust;
    }
    vec3 tangent = slope - plane * dot(plane, slope);
    vec3 normal = normalize(plane + tangent * rough);
    float texel = min(span, max(.46 * span, pixel * 1.72));
    landScan(base, normal, worldPosition.xz, h, texel, rock * (1. - max(max(snow, ice), lake)));

    float cosine = max(0., dot(normal, beamDirection()));
    float visibility = 0.;
    if (cosine > 0. && beamDirection().y > 0.)
        visibility = sunlightVisibility(h, fine, footprint);
    float ao = clamp(.91 + 1.36 * data.convexity + .74 * data.ridge, .56, 1.17);
    vec3 ambient = surfaceSky(h,localOffset);
    vec3 sky = ambient * vec3(1.34, 1.18, 1.09) * (.81 + .19 * plane.y);
    vec3 direct = beamLight(h * .001) * beam;
    // Bounce from snow and pale talus illuminates shaded walls.
    float bounce = (.031 + .236 * exposed) * (.91 - .82 * plane.y) * max(0., beamDirection().y);
    float cover = frame.season.y * (1. - smoothstep(-12., 20., frame.season.z));
    sky += ambient * vec3(.77, 1.02, 1.49) * (cover * smoothstep(1410., 2650., h) * (.72 - .33 * plane.y));
    bounce += .25 * cover * exposed * (1. - .44 * plane.y) * max(0., beamDirection().y);
    return base * (ao * (sky + bounce * direct) + direct * (visibility * cosine));
}
#endif
