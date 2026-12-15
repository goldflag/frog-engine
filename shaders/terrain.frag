#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "local_light.glsl"
#include "pages.glsl"
#include "bay.glsl"
#include "street_lights.glsl"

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

#include "planet_water.glsl"
#include "lakeside.glsl"
#include "runway_surface.glsl"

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

// Progressively wider DEM samples give crags and valley walls a soft cast
// shadow. The first three samples cover nearby Swiss relief if available.
// The long ray always continues onto the regional map beyond the inner tile.
float sunlightVisibility(float h, float fine, float footprint) {
    vec3 sun = beamDirection();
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
        // The Alpine bake rejects elevations above 4,700 m.
        if (h + r * gradient >= 4700. || occlusion >= 1.)
            break;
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

// Different zoom levels can coexist within a draw. Fade missing neighbours
// to their parents. Everything beyond the tile pyramid uses the same global
// imagery that fills the visible disc from space.
float tileHeight(PageSample page, vec2 offset) {
    vec3 uv = page.uv + vec3(offset / 256., 0.);
    return max(0.,pageElevation(page,uv));
}
#include "alpine.glsl"

// All frequencies are integral divisors of the 8192 m origin period.
// Fractures and strata stay fixed through tile changes and the date line.
void fineRelief(inout vec3 albedo, inout vec3 slope, vec3 normal, float weight, float footprint) {
    if (footprint >= 39. || weight <= .001)
        return;
    mat3 axes = tangentToEarth();
    vec3 point = seaPoint(axes, localOffset, normal.y) + (axes * normal) * worldPosition.y;
    vec3 plane = axes * slope;
    vec4 grain = surfaceGrain(point, plane, 512., footprint);
    float cliff = 1. - smoothstep(.51, .87, dot(slope, normal));
    if (cliff > .0) {
        vec2 bed = vec2(dot(point, vec3(1., -2., 1.)) / 2048., worldPosition.y / 512. + .011 * grain.w);
        vec3 layer = textureLod(rockMap, bed, log2(max(1., footprint))).rgb * 2. - 1.;
        grain.w += cliff * .69 * layer.r;
        grain.xyz += .55 * cliff * layer.b * (axes * normal);
    }
    if (footprint < 5.) {
        grain += .71 * (1. - smoothstep(1., 5., footprint)) * surfaceGrain(point, plane, 64., footprint);
        if (footprint < .75)
            grain += .56 * (1. - smoothstep(.18, .75, footprint)) * surfaceGrain(point, plane, 8., footprint);
    }
    // The DEM and reflectance image already contain relief at the
    // scale of the measured ridges. Fade the fine rock normal into
    // that measured slope as the camera backs away.
    float strength = weight * (1. - smoothstep(16., 39., footprint));
    strength *= 1.-.62*smoothstep(.28,2.85,footprint);
    albedo *= clamp(1. + strength * grain.w * .53, .46, 1.55);
    vec3 grainNormal = transpose(axes) * grain.xyz;
    grainNormal -= slope * dot(slope, grainNormal);
    slope = normalize(slope + strength * .38 * grainNormal);
}
float soundedDepth(PageSample page,vec2 shift) {
    return max(0.,-pageElevation(page,page.uv+vec3(shift/256.,0.)));
}
// Blend the source samples before evaluating lighting. A pixel on a fading
// tile edge pays for one material evaluation regardless of its parent count.
void samplePage(PageSample page, vec2 mt, float weight, inout vec3 photo, inout vec4 relief,
                inout Seafloor seafloor) {
    vec4 sampleData=textureLod(pagePhoto, page.uv, 0.);
    photo += weight*sampleData.rgb;
    float signedLevel=pageElevation(page,page.uv);
    if(page.bathymetry && sampleData.a>0.) {
        float d=max(0.,-signedLevel);
        vec2 grade=vec2(0.);
        if(d<16. && page.scale<38.) {
            vec2 probe=vec2(clamp(12./page.scale,1.,4.),0.);
            grade=vec2(soundedDepth(page,probe)-soundedDepth(page,-probe),
                       soundedDepth(page,probe.yx)-soundedDepth(page,-probe.yx))/(2.*page.scale*probe.x);
        }
        float trusted=weight*sampleData.a;
        seafloor.path-=trusted*signedLevel;
        seafloor.weight+=trusted;
        seafloor.grade+=trusted*grade;
        if(page.opticalDepth)seafloor.optical+=trusted;
    }
    float h = max(0.,signedLevel);
    vec2 gradient;
    float ridge;
    if (frame.season.y > 0. && h > 1320. && page.scale < 86.)
        mountainSlope(page, mt, h, gradient, ridge);
    else {
        float e = tileHeight(page, vec2(1., 0.)), w = tileHeight(page, vec2(-1., 0.));
        float n = tileHeight(page, vec2(0., -1.)), s = tileHeight(page, vec2(0., 1.));
        gradient = vec2(e - w, s - n) / max(2., 2. * page.scale);
        ridge = (h - (e + w + n + s) * .25) / max(1., page.scale);
    }
    relief += weight * vec4(h, gradient, ridge);
}
vec3 shadePages(vec3 photo, vec4 relief, vec3 normal, float footprint, float beam, float skylightWeight, out float water,
                out float pack) {
    float h = relief.x;
    vec2 gradient = relief.yz;
    float ridge = relief.w;
    vec3 slope = normalize(normal - vec3(gradient.x, 0., gradient.y));
    float brightness = dot(photo, luma);
    float latitude = abs(normal.y * frame.globe.y - normal.z * frame.globe.x);
    float snowline = mix(4950., 610., smoothstep(.26, .98, latitude));
    float deposition =
        smoothstep(snowline - 520., snowline + 310., h) * smoothstep(.54, .90, dot(slope, normal));
    float snow = max(smoothstep(.35, .82, brightness), deposition * smoothstep(.13, .41, brightness));
    snow *= smoothstep(-.13, -.01, photo.b - photo.r);
    float barren;
    pack = seasonalSnow(h, slope, normal, clamp(3.56 * ridge, -.56, .94));
    vec3 albedo = mountainAlbedo(photo, h, pack, snow, barren);
    albedo *= 1. - .19 * weatherRain() * (1. - snow);
    water = waterFromPhoto(photo, h, gradient);
    if (frame.world.w == 2.) {
        albedo = mix(vec3(.08, .16, .06), vec3(.69, .78, .87), smoothstep(1300., 3600., h));
    }
    float rock = mix(.22, 1., smoothstep(.035, .55, length(gradient))) * (1. - water) * (1. - .69 * snow);
    fineRelief(albedo, slope, normal, rock * (1. - .31 * barren), footprint);
    float solar = dot(normal, frame.sun.xyz);
    float cosine = max(0., dot(slope, beamDirection()));
    vec3 sky = mix(surfaceSky(h,localOffset), skyAt(solar), smoothstep(14000.,36000.,length(localOffset))) * vec3(1.38, 1.22, 1.) * (.65 + .35 * slope.y);
    sky*=skylightWeight;
    vec3 direct = beamLightAt(h * .001, dot(normal,beamDirection())) * beam;
    return albedo * (sky + direct * cosine) * clamp(1. + .83 * ridge, .65, 1.24);
}
vec3 outsideAlps(vec2 angle, vec3 normal, vec3 ray, float footprint, float distanceM, float beam, float skylightWeight, out float zoom,
                 out vec4 source, out float pack, out Seafloor seafloor) {
    seafloor=Seafloor(0.,0.,vec2(0.),0.);
    pack = 0.;
    vec3 result = vec3(0.);
    float parent = 1.;
    zoom = 0.;
    source = vec4(0.);
    if (frame.stream.y > 0. && poleFade(angle) > 0.) {
        vec2 mt = mercatorOffset(angle);
        vec3 photo = vec3(0.);
        vec4 relief = vec4(0.);
        float target = pageLimit(angle, max(footprint * .67, distanceM / 1750.));
        for (int z = min(pageMaxZoom, int(ceil(target))); z >= 6 && parent > .0001; --z) {
            PageSample page;
            if (!lookup(mt, z, target, page))
                continue;
            float alpha = page.weight * poleFade(angle);
            samplePage(page, mt, parent * alpha, photo, relief,seafloor);
            zoom += parent * alpha * float(z);
            parent *= 1. - alpha;
        }
        // An aerial tile may arrive before either global layer.
        vec4 overlay = regionalImage(angle,distanceM,footprint,14,zoom);
        photo = overlay.rgb + (1.-overlay.a)*photo;
        relief = parent < .9999 ? relief / (1.-parent) : vec4(worldPosition.y,0.,0.,0.);
        parent *= 1.-overlay.a;
        float weight = 1. - parent;
        if (weight > .0001) {
            float water;
            vec4 ground = regionalRelief(angle,distanceM,footprint*.67,relief,true);
            result = weight * shadePages(photo / weight, ground, normal, footprint, beam, skylightWeight, water, pack);
            pack *= weight;
            source = vec4(photo, weight * water);
        }
    }
    float night = 1. - smoothstep(-.2, .03, dot(normal, frame.sun.xyz));
    if (night > 0. && parent < 1.) {
        result += (1. - parent) * nightGlow(textureLod(earthPhoto, mapUV(angle), 0.).a,
                                            dot(normal, frame.sun.xyz), angle, distanceM, source.rgb / (1. - parent));
    }
    if (parent > .0001) {
        result += parent * worldSurface(normal, ray, distanceM, false);
        if (distanceM < 62000.) {
            vec3 photo = textureLod(earthPhoto, mapUV(angle), .0).rgb;
            source += parent * vec4(photo, ocean(photo, worldPosition.y) *
                                               (1. - smoothstep(36000., 62000., distanceM)));
        }
    }
    return result;
}

void main() {
    vec2 dx = dFdx(localOffset), dy = dFdy(localOffset);
    float dhx = dFdx(worldPosition.y), dhy = dFdy(worldPosition.y);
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
        if (temporalScene)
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
    vec4 source = vec4(0.);
    Seafloor seafloor=Seafloor(0.,0.,vec2(0.),0.);
    float water=0.,lit=1.,coast=0.,coverage=0.,shelter=0.,gloss=0.;
    float beam = sunTransmission(ray * rangeM);
    vec2 valley=vec2(1.);
    float pack = 0.;
    if (city < 1.) {
        float streamedPack = 0.;
        if (local < 1.) {
            valley=reliefVisibility(localOffset,worldPosition.y);
            lit=valley.x;
            surface = outsideAlps(angle, normal, ray, footprint, rangeM, beam*lit, valley.y,zoom, source, streamedPack,seafloor);
        }
        if (local > 0.) {
            Maps data = sampleTerrain(mapDx, mapDy, footprint, fine);
            float alpsZoom = 13. + 2. * fine;
            data.photo = regionalPhoto(angle,rangeM,footprint,data.photo,fine>.5 ? 15 : 14,alpsZoom);
            vec4 ground = regionalRelief(angle,rangeM,footprint*.67,
                                         vec4(data.height,data.gradient,data.convexity),true);
            data.height = ground.x;
            data.gradient = ground.yz;
            data.convexity = ground.w;
            float lake;
            float span = max(length(vec3(dx, dhx)), length(vec3(dy, dhy)));
            float pixel = 2. * frame.upTan.w * rangeM / frame.viewport.y;
            vec3 alps = surfaceRadiance(data, footprint, span, pixel, fine, beam, lake, pack);
            pack *= local;
            if (frame.sun.y < .04)
                alps +=
                    nightGlow(textureLod(earthPhoto, mapUV(angle), 0.).a, frame.sun.y, angle, rangeM, data.photo);
            surface = mix(surface, alps, local);
            zoom = mix(zoom, alpsZoom, local);
            source = mix(source, vec4(data.photo, lake), local);
        }
        // Both charts can cover a meadow. Retain the surveyed water
        // and cleared road masks where only streamed tiles are present.
        float snowCover = pack + (1. - local) * streamedPack;
        vec4 land = vectorGround(angle, footprint, coverage);
        float brook=.0;
        if (coverage > .0) {
            if(land.g>.001 && footprint<15.) brook=min(land.g,brookCoverage(angle,footprint));
            // Alpine meadows already have survey colour and terrain
            // lighting. Keep mapped paths without flattening the slope.
            vec4 mapped = land;
            mapped.b *= 1. - max(snowCover, local * smoothstep(1080., 1770., worldPosition.y));
            mapped.r *= 1. - local * smoothstep(1180., 2120., worldPosition.y) * smoothstep(310., 1850., rangeM);
            mapped.r *= 1. - pack;
            // Forest polygons express canopy cover. Retain exposed rock
            // and light gradients on steep ground underneath those crowns.
            vec3 hill=cross(vec3(dx,dhx),vec3(dy,dhy));
            float up=abs(hill.z)/max(1.e-7,length(hill));
            mapped.b*=.14+.86*smoothstep(.49,.94,up);
            // Mapped tree cover is a classification, not an unlit
            // lawn. Keep the survey visible through the canopy.
            mapped.b*=1.-.56*seafloor.weight;
            mapped.b*=1.-smoothstep(.0,.071,brook);
            surface = vectorSurface(surface, mapped, coverage, angle, ray, dx, dy, footprint, rangeM,
                                    worldPosition.y,valley,gloss);
        }
        // A grazing pixel can see metres down the forest floor while
        // still subtending only a few centimetres across the slope.
        bool detailed = rangeM < 112. && footprint < .62;
        bool forest = rangeM < 245. && footprint < 14. && (land.b > .79 || (coverage == 0. && source.g < .102));
        if ((detailed || forest) && worldPosition.y > .55) {
            vec2 mt = mercatorOffset(angle);
            Habitat site = worldGrass(mt, land, coverage, source.rgb, local > .5 || (coverage == 0. && zoom >= 13.));
            site.cover *= 1. - snowCover;
            surface = grassFloor(surface, mt, site, rangeM, footprint, rockMap);
            if (detailed)
                surface = fieldScan(surface, mt, site.wood, site.cover, footprint);
        }
        if (frame.shadow.w > 0. && frame.site.w > 1. && rangeM < 6800.) {
            vec2 chart = frame.site.xy + angle * vec2(frame.site.z, 6371000.);
            float objects = visibility(vec3(chart.x, worldPosition.y, chart.y), vec3(0., 1., 0.));
            surface *= 1. - (1. - objects) * (.19 + .46 * beam*lit);
            lit*=objects;
        }
        if(snowfall()>0.){
            vec3 slope=cross(vec3(dx,dhx),vec3(dy,dhy));
            float top=abs(slope.z)/max(.000001,length(slope));
            surface=freshSnow(surface,fract(mercatorOffset(angle)),footprint,top,land.r*coverage,lit*beam,worldPosition.y);
        }
        if (local < 1. && worldPosition.y < .5 && rangeM < 62000.) {
            float openSea = deepOcean(angle, worldPosition.y) * (1. - local) *
                            (1. - smoothstep(36000., 62000., rangeM));
            source.a = max(source.a, openSea);
            // Preserve Sentinel bottom detail in the optical model.
            source.rgb = mix(source.rgb, vec3(.002, .012, .044),
                             openSea * (1.-smoothstep(.001,.15,max(shallowSignal(source.rgb),marineSignal(source.rgb)))));
        }
        float mapped=land.g-brook;
        if(brook>0.)
            surface=mix(surface,streamRadiance(surface,localOffset,worldPosition.y,footprint,lit*beam),brook*coverage);
        if(coverage>.02 && frame.site.w==4. && rangeM<1900. && footprint<4.2 && mapped<.99){
            float level=lakeLevel(angle);
            if(level>-10000.)
                mapped=lakeEdge(surface,land,angle,worldPosition.y,level,footprint,rangeM,lit*beam,dot(normal,beamDirection()));
        }
        water = mix(source.a, mapped, coverage) * (1. - pack);
        if (seafloor.optical > .0) {
            // The dry strand and the channel migrate between passes.
            // Use the measured infrared waterline across the bank and
            // resume the regular mapping beyond this image footprint.
            float path=seafloor.path/max(.0001,seafloor.weight);
            // At the strand, a water pixel can still carry an old
            // mosaic colour from another tide. Keep the optically thin
            // water film up to the first dry centimetres of sand.
            float wet=smoothstep(-.48,.035,path);
            water=mix(water,wet,seafloor.optical);
        }
        // Positive on the wet side. A wider footprint measures proximity
        // to a bank without relying on registration of the satellite pass.
        if (coverage > .02 && footprint < 10. && brook<=0.) {
            float valid;
            vec4 shore = vectorGround(angle, 13., valid);
            coast = (land.g - shore.g) * valid * coverage * (1. - smoothstep(3., 10., footprint));
            if (coast < -.012)
                surface = wetBank(surface, source.rgb, normal, localOffset, land, worldPosition.y, footprint,
                                  coast, lit*beam);
        }
        if (water > .001)
            shelter=waterShelter(angle,coverage,rangeM);
    }
    if (city > 0.) {
        vec3 info;
        float bayGloss, bayZoom;
        vec3 localBay = bayRadiance(bay, worldPosition.y, ray, rangeM, footprint, bayDx, bayDy, beam,
                                    info, bayGloss, bayZoom);
        if (frame.sun.y < .04 && rangeM > 2100. && info.x < 1.) {
            float distant = smoothstep(2100.,5600.,rangeM);
            vec2 uv = mapUV(angle);
            vec4 lightMap = textureLod(earthPhoto,uv,0.);
            localBay += nightGlow(lightMap.a,frame.sun.y,angle,rangeM,lightMap.rgb) * (.82*distant);
        }
        gloss = mix(gloss, bayGloss, city);
        surface = mix(surface, localBay, city);
        zoom = mix(zoom, bayZoom, city);
        water = mix(water, info.x, city);
        lit = mix(lit, info.y, city);
        coast = mix(coast, info.z, city);
        shelter = mix(shelter, bayShelter(bay), city);
        coverage = mix(coverage, 1., city);
    }
    if (runwayInfo.x != 0u && away<27400. && footprint<145.) {
        runwaySurface(angle,dx,dy,ray,worldPosition.y,rangeM,lit*beam,surface,water,gloss);
    }
    if (water > .001) {
        vec3 waves = planetWater(source.rgb, normal, ray, localOffset, worldPosition.y, rangeM, footprint,
                                 coverage, lit, max(.0, coast), shelter, angle, city,seafloor);
        surface = mix(surface, waves, water);
    }
    if(lighting.bounds.w>0. && rangeM<158.) {
        vec2 chart=frame.site.xy+angle*vec2(frame.site.z,6371000.);
        vec3 pos=vec3(chart.x,worldPosition.y,chart.y);
        float wet=weatherRain();
        vec2 h=vec2(0.);
        if(wet>.01) {
            vec2 local=fract(mercatorOffset(angle))*512.;
            h=(textureLod(rockMap,local*.25,max(0.,log2(max(.001,footprint)*20.))).yz-.5)*.046;
        }
        float snow=snowfall();
        vec3 albedo=mix(vec3(.096,.088,.074),vec3(.58,.60,.63),snow);
        surface+=localLight(pos,normalize(vec3(h.x,1.,h.y)),ray,wet,.94,albedo);
    }
    vec4 banks = orbitalClouds(surface,ray,normal,rangeM,true);
    vec3 result = clearPerspective(surface, ray, rangeM * .001, worldPosition.y * .001, 1.);
    // Above the troposphere almost all of the optical depth is at the ground
    // end of the path. Integrate the exponential profile there analytically.
    if (frame.eye.y > 18000.) {
        float cosine = max(.065, -dot(normal, ray));
        vec2 column = exp(-invScale * (worldPosition.y * .001)) / (invScale * cosine);
        vec3 high = airAt(surface, ray, column, 2., dot(normal, frame.sun.xyz));
        result = mix(result, high, smoothstep(18000., 64000., frame.eye.y));
    }
    // Clouds are in front of the ground in both atmosphere regimes.
    result = weatherVolume(result*(1.-banks.a)+banks.rgb,ray,rangeM);
    if (frame.world.w == 1. || frame.world.w == 3.) {
        float level = frame.world.w == 1. ? lodLevel : zoom;
        vec3 tint = .5 + .5 * cos(vec3(0., 2.1, 4.2) + 2.4 * level);
        result = mix(result, .44 * tint, .54);
    }
    if (mesh < 1.)
        result = mix(background(ray), result, mesh);
    color = displayColor(result);
    // Preserve zero for the analytical background. Only the temporal path
    // samples this auxiliary channel; the direct sRGB attachment stays opaque.
    if (temporalScene && water > .5)
        color.a = skipLocalLight;
    else if (temporalScene && color.a == 1. && rangeM < 600. && frame.site.w != 0.) {
        vec3 sunlight = beamLight(worldPosition.y * .001) * (lit * beam * max(0., beamDirection().y));
        vec3 diffuse = sunlight + surfaceSky(worldPosition.y) * vec3(1.39, 1.22, 1.);
        color.a = diffuseHint(surface / max(diffuse, vec3(.012)), sunlight, diffuse);
    }
    if (temporalScene && gloss>.01 && rangeM<185. && water <= .5)
        color.a=1.+gloss*(1.-water)*coverage;
}
