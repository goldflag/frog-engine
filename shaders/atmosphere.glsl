#ifndef FROG_ATMOSPHERE_GLSL
#define FROG_ATMOSPHERE_GLSL
#include "pages.glsl"
#include "optics.glsl"

// Smooth lattice noise and analytic derivatives. The sky uses only the value.
float hash12(vec2 p) {
    vec3 v = fract(p.xyx * vec3(0.1031, 0.1030, 0.0973));
    v += dot(v, v.yzx + 33.33);
    return fract((v.x + v.y) * v.z);
}

vec3 lattice(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    vec2 a = vec2(hash12(i), hash12(i + vec2(1.0, 0.0)));
    vec2 b = vec2(hash12(i + vec2(0.0, 1.0)), hash12(i + vec2(1.0)));
    vec2 g = mix(a, b, f.y);
    vec2 t = fract(p);
    vec2 slope = vec2(g.y - g.x, mix(b.x - a.x, b.y - a.y, f.x)) * (6.0 * t * (1.0 - t));
    return vec3(mix(g.x, g.y, f.x) - 0.5, slope);
}

vec3 viewRay() {
    vec2 p = (gl_FragCoord.xy - frame.sampleInfo.xy) * (2.0 / frame.viewport.xy) - 1.0;
    return normalize(frame.forwardTime.xyz + p.x * frame.rightTan.w * frame.rightTan.xyz -
                     p.y * frame.upTan.w * frame.upTan.xyz);
}

#include "color.glsl"
#include "weather.glsl"
#include "sky_radiance.glsl"
#include "night_sky.glsl"

// Average density along a finite ray over terrain. The two-point Gauss rule
// includes the dip below the tangent over long distances. Both endpoints are
// measured above their local ground datum.
vec3 aerialPerspective(vec3 surface, vec3 ray, float distanceKm, float groundKm, float reflectedSky) {
    float dip = distanceKm * distanceKm * (1000.0 * frame.world.y / 12.0);
    float a = max(mix(frame.eye.y * 0.001, groundKm, 0.211325) - dip, 0.0);
    float b = max(mix(frame.eye.y * 0.001, groundKm, 0.788675) - dip, 0.0);
    vec2 column = 0.5 * distanceKm * (exp(-a * invScale) + exp(-b * invScale));
    // Reflected cloud radiance already accounts for cloud transmission.
    // Do not darken it again with the ground's direct-light shadow.
    vec3 ground = surface * mix(weatherShadow(ray * (distanceKm * 1000.)), 1., reflectedSky);
    vec3 air = airAt(ground, ray, column * .85, .5 * (a + b), frame.sun.y);
    return weatherVolume(air, ray, distanceKm * 1000.);
}

vec3 aerialPerspective(vec3 surface, vec3 ray, float distanceKm, float groundKm) {
    return aerialPerspective(surface, ray, distanceKm, groundKm, 0.);
}

// Surface radiance from the global basemap. Alpha contains emission, independent
// of the day texture. A single sun in ECEF fixes the terminator on the globe.
float ocean(vec3 rgb, float h) {
    return (1. - smoothstep(1., 45., h)) * (1. - smoothstep(.012, .09, rgb.r + .50 * rgb.g)) *
           smoothstep(-.003, .004, rgb.b - rgb.r);
}
vec3 blueWater(vec3 rgb) {
    return vec3(.002, .016, .058) + min(rgb * vec3(.4, .68, .82), vec3(.025, .18, .26));
}
#include "night_ground.glsl"
#include "ocean_colour.glsl"
// The same tile pyramid spans both paths. At continental scales the planet
// is analytical, so sample colour from pages before the local mesh appears.
vec3 orbitalPhoto(vec3 normal, vec3 base, float footprint) {
    if (frame.stream.y <= 0. || frame.eye.y >= 4500000. || footprint > 5200.)
        return base;
    vec2 angle = angularDelta(normal);
    float target = pageLimit(angle, footprint);
    if (target <= 5. || poleFade(angle) == 0.)
        return base;
    vec2 mt = mercatorOffset(angle);
    vec3 color = vec3(0.);
    float parent = 1.;
    for (int z = min(13, int(ceil(target))); z >= 6 && parent > .0001; --z) {
        PageSample page;
        if (!lookup(mt, z, target, page))
            continue;
        float a = page.weight * poleFade(angle);
        vec3 tile = textureLod(pagePhoto, page.uv, 0.).rgb;
        color += tile * (parent * a);
        parent *= 1. - a;
    }
    return color + parent * base;
}
vec3 worldSurface(vec3 normal, vec3 ray, float distanceM, bool usePages) {
    vec2 uv = globalUV(normal);
    float facing = max(.065, -dot(ray, normal));
    float stepM = distanceM * 2. * frame.upTan.w / frame.viewport.y;
    float mip = max(0., log2(max(.0001, stepM / (4886. * sqrt(facing)))) - .4);
    vec4 photo = textureLod(earthPhoto, uv, mip);
    if (usePages)
        photo.rgb = orbitalPhoto(normal, photo.rgb, stepM * .74 / sqrt(facing));
    float h = textureLod(earthDEM, uv, max(0., mip - 1.)).r * 65535.;
    float water = ocean(photo.rgb, h);
    // A bright turquoise bank at zero elevation is water, even when
    // brighter than the dark-water classifier's entire range.
    float shelf = max(shallowSignal(photo.rgb),marineSignal(photo.rgb))*(1.-smoothstep(1.,28.,h));
    water = max(water,shelf);
    float noon = dot(normal, frame.sun.xyz);
    float direct = noon;
    if (water < 1. && mip < 3.) {
        vec2 du = vec2(1. / 4096., 0.);
        vec2 dv = vec2(0., 1. / 2048.);
        float e = textureLod(earthDEM, uv + du, 0.).r;
        float w = textureLod(earthDEM, uv - du, 0.).r;
        float s = textureLod(earthDEM, uv + dv, 0.).r;
        float n = textureLod(earthDEM, uv - dv, 0.).r;
        vec3 polar = vec3(0., frame.globe.y, -frame.globe.x);
        vec3 east = cross(polar, normal);
        float parallel = max(.02, length(east));
        east /= parallel;
        vec3 south = cross(east, normal);
        vec3 slope = normalize(normal - 5.3 * ((e - w) / parallel * east + (s - n) * south));
        direct = mix(dot(slope, frame.sun.xyz), noon, smoothstep(1.2, 3., mip));
    }
    vec3 land = photo.rgb * .76 + .21 * sqrt(photo.rgb);
    vec3 sea = blueWater(photo.rgb);
    if (water > .0 && measuredOcean())
        sea = marineAlbedo(waterColumn(uv,max(0.,mip-1.)),photo.rgb,1.,0.);
    vec3 base = mix(land, sea, water);
    if (frame.world.w == 2.)
        base = mix(mix(vec3(.14, .17, .092), vec3(.72), smoothstep(900., 4100., h)), vec3(.009, .045, .092),
                   water);
    vec3 daylight = sunlightAt(.001 * h, noon);
    vec3 ambient = skyAt(noon) * vec3(1.5, 1.29, 1.12);
    vec3 ground = base * (ambient + daylight * max(0., direct) * 1.07);
    if (water > 0.) {
        float reflection = max(dot(reflect(ray, normal), frame.sun.xyz), 0.);
        float ripple = .13 * pow(reflection, 26.) + .54 * pow(reflection, 186.);
        ground += water * (daylight * ripple * (.26 + .74 * pow(1. - facing, 2.)) +
                           ambient * .17 * pow(1. - facing, 3.));
    }
    return ground + nightGlow(photo.a, noon, angularDelta(normal), distanceM, photo.rgb);
}

// Ground and orbital rays meet the same spherical ice shell. Resolve the
// global cloud map's coarse edges into finer fields in Earth-fixed space.
vec3 cloudDeck(vec3 surface, vec3 ray, vec3 normal, float distanceM) {
    float enabled = cloudAmount() * smoothstep(10500., 44000., frame.eye.y);
    if (enabled <= 0.)
        return surface;
    const float shell = 8800.;
    float r = 1. / frame.world.y;
    float b = -(r + frame.eye.y) * ray.y;
    float c = (frame.eye.y - shell) * (2. * r + frame.eye.y + shell);
    float cloudDistanceM = c / max(.001, b + sqrt(max(0., b * b - c)));
    vec3 at = normalize(vec3(0., r + frame.eye.y, 0.) + ray * cloudDistanceM);
    float facing = max(.08, -dot(ray, at));
    float solar = dot(frame.sun.xyz, at);
    float footprint = cloudDistanceM * 2. * frame.upTan.w / (frame.viewport.y * facing);
    float mip = max(0., log2(max(.01, footprint / 9772.)));
    float raw = textureLod(earthClouds, globalUV(at), mip).r;
    float shadow =
        textureLod(earthClouds, globalUV(normal + frame.sun.xyz * .002 / max(.24, solar)), mip + .1).r;
    // Match the viewer's explicit cover adjustment on the orbital shell
    // and its shadow. Regional weather by itself preserves the global map.
    float bias = frame.metering.w;
    // Fill the gaps while preserving density variation in the original
    // cloud bands, even at full coverage.
    vec2 mask = max(vec2(raw, shadow) + min(0., bias), 0.);
    mask = mix(mask, vec2(1.), .60 * max(0., bias));
    raw = mask.x;
    shadow = mask.y;
    vec3 source = surface * (1. - .45 * enabled * smoothstep(.16, .85, shadow));
    if (raw < .025 || cloudDistanceM >= distanceM)
        return source;
    float relief = 0.;
    if (footprint < 4200.) {
        vec3 position = cloudField().eastUpSouth * at * (r + shell);
        float billow = cellular(position / 49152.) - .525;
        float puff = cellular(position.zxy / 12288.) - .525;
        float wisp = cellular(position.yzx / 3072.) - .525;
        relief = .71 * billow * (1. - smoothstep(900., 4200., footprint)) +
                 .46 * puff * (1. - smoothstep(240., 1300., footprint)) +
                 .30 * wisp * (1. - smoothstep(60., 420., footprint));
    }
    float cloud = raw + relief * smoothstep(.025, .39, raw);
    float cover = smoothstep(.06, .83, cloud) * smoothstep(0., 240., distanceM - cloudDistanceM);
    vec3 white = vec3(.94, .96, 1.);
    vec3 direct = sunlightAt(8.8, solar) * max(0., solar) * (.84 + .32 * cloud + .23 * relief);
    vec3 clouds = white * (skyAt(solar) + direct);
    return mix(source, clouds, enabled * cover);
}

vec3 space(vec3 ray) {
    float radius = .004653 * frame.celestial.x;
    float height = max(.0, frame.eye.y * .001);
    float angle = length(ray - apparentSun(height));
    float pixel = min(.004, 1.35 * frame.upTan.w / frame.viewport.y);
    float disk = 1. - smoothstep(radius - pixel, radius + pixel, angle);
    float radial = min(1., angle / radius);
    float limb = .44 + .69 * sqrt(max(0.,1.-radial*radial));
    // Normalisation is E_sun / pi. A uniform disk subtends pi*r^2.
    // Apply extinction before the sensor saturates, so the setting sun
    // survives a long slant path and the red limb lasts beyond the blue.
    float aureole = .61 * exp(-angle * 37.) + 9. * exp(-angle * 144.) + 48. * exp(-angle * 310.);
    vec3 source = solarSpectrum * frame.celestial.y * (disk * limb / (radius * radius) + aureole);
    float projection = clamp(dot(ray,frame.forwardTime.xyz), .15, 1.);
    float rayPixel = 2. * frame.upTan.w / frame.viewport.y * projection * sqrt(projection);
    return celestialLight(ray,source,rayPixel);
}

// Integrate through the visible portion of the atmosphere. This works both
// inside and outside the shell. No atmosphere is added to rays missing it.
vec3 background(vec3 ray) {
    const float top = skyCeiling;
    float r = .001 / frame.world.y;
    float height = max(frame.eye.y * .001, .001);
    float b = (r + height) * ray.y;
    float c = height * (2. * r + height);
    float earthDisc = b * b - c;
    bool land = b < 0. && earthDisc >= 0.;
    float atmoDisc = b * b + (top - height) * (2. * r + top + height);
    if (atmoDisc <= 0. || (height >= top && b >= 0.))
        return space(ray);
    float start = max(0., -b - sqrt(atmoDisc));
    float end = land ? c / (sqrt(max(earthDisc, 0.)) - b) : max(0., sqrt(atmoDisc) - b);
    vec3 normal, trans, scatter;
    if (!land && frame.eye.y < 28000.) {
        // Remap to place more samples along the rapidly varying limb.
        // Keep the actual sun and star positions at full screen resolution.
        float horizon = skyHorizon(height);
        float angle = asin(clamp(ray.y,-1.,1.));
        float v = sqrt(max(0.,(angle - horizon) / (.5 * PI - horizon)));
        float edge = .5 / float(textureSize(sampler2DArray(weatherLight, repeatLinear),0).x);
        vec2 uv = vec2(skyAzimuth(ray), clamp(.5 * v, edge, .5 - edge));
        scatter = weatherLighting(vec3(uv,3.)).rgb;
        trans = weatherLighting(vec3(uv+vec2(.0,.5),3.)).rgb;
    } else {
        scatter = skyRadiance(ray,r,height,start,end,trans,normal);
    }
    vec3 source;
    if (land) {
        source = worldSurface(normal, ray, end * 1000., true);
        source = cloudDeck(source, ray, normal, end * 1000.);
    } else {
        source = space(ray);
    }
    // Bound the direct beam after the spectral filter. Unresolved drops
    // and clouds then see a finite sensor highlight, as does the HDR path.
    vec3 integrated = min(source * trans, vec3(64.)) + scatter;
    return weatherVolume(cirrus(ray, frame.eye.y, integrated), ray, end * 1000.);
}

#endif
