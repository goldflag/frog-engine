#ifndef FROG_PLANET_WATER
#define FROG_PLANET_WATER
#include "swell.glsl"
#include "sea.glsl"
#include "atlas.glsl"
#include "water_sky.glsl"

// In the absence of a vector water polygon, infer water from the source
// image and elevation. Blue mountain shadow alone is insufficient.
float waterFromPhoto(vec3 photo, float h, vec2 gradient) {
    float flatness = 1. - smoothstep(.002, .034, length(gradient));
    float blue = smoothstep(.006, .044, photo.b - photo.r);
    float dark = 1. - smoothstep(.088, .18, photo.g);
    float cold = 1. - smoothstep(2600., 3600., h);
    float shoals = max(shallowSignal(photo),marineSignal(photo)) * (1.-smoothstep(.55,5.,h));
    return max(max(ocean(photo, h), blue * dark * cold) * flatness,shoals);
}

// Share one filterable derivative field between rock, wet banks and
// ripples. Three projections avoid a singularity near the equator.
vec4 surfaceGrain(vec3 pos, vec3 direction, float period, float footprint) {
    vec3 uv = pos / period;
    vec3 w = direction * direction;
    float lod = log2(max(1., 480. * footprint / period));
    vec3 x = (textureLod(rockMap, uv.yz, lod).rgb * 2. - 1.) * w.x;
    vec3 y = (textureLod(rockMap, uv.zx, lod).rgb * 2. - 1.) * w.y;
    vec3 z = (textureLod(rockMap, uv.xy, lod).rgb * 2. - 1.) * w.z;
    vec3 gradient = vec3(y.b + z.g, z.b + x.g, x.b + y.g);
    return vec4(gradient, x.r + y.r + z.r);
}
vec3 capillary(vec3 pos, mat3 axes, float period, float footprint) {
    vec4 grain = surfaceGrain(pos, axes[1], period, footprint);
    return vec3(dot(axes[0], grain.xyz), dot(axes[2], grain.xyz), grain.w);
}

#include "basin.glsl"

// Unpolarised dielectric reflectance for an air / water interface.
float waterFresnel(float c) {
    const float eta2 = 1.333 * 1.333;
    float t = sqrt(eta2 - 1. + c * c);
    vec2 ci = vec2(c, eta2 * c);
    vec2 r = (ci - t) / (ci + t);
    return .5 * dot(r, r);
}

// Projected area favours fronts facing the viewer. At the horizon the
// along-view slope of visible Gaussian facets tends to a Rayleigh variate
// with mean sqrt(pi/2) sigma. Preserve the resolved cross-wave direction.
vec3 visibleWaterNormal(vec3 normal, vec3 ray, float grazing, vec2 slope, float sigma) {
    vec3 tangent = ray + grazing * normal;
    float run = length(tangent);
    vec3 along = tangent / max(.001, run);
    vec3 s = vec3(slope.x, 0., slope.y);
    float component = dot(s, along);
    float visibility = sigma * run / max(.001, sigma * run + grazing);
    float mean = sigma * visibility * (.56 + .48 * visibility);
    float face = mean + component * (1. - .205 * visibility);
    // A downward reflection will meet the next wave. Broaden that dark
    // portion of the lobe instead of sampling an inverted sky.
    float floorSlope = -.41 * grazing / max(.01, run);
    float gap = face - floorSlope;
    face = floorSlope + .5 * (gap + sqrt(gap * gap + .041 * sigma * sigma));
    return normalize(normal - s - (face - component) * along);
}

// The sun samples slopes in wind / crosswind coordinates. A narrow
// Gaussian core supplies isolated sparks with a smaller, broader tail for
// the rarer steep facets. Both are normalised in slope space.
float waterGlitter(vec3 normal, vec3 ray, vec3 sun, float grazing, float sunY, vec2 slope,
                   vec2 wind, float roughness, float flicker) {
    vec3 halfWay = normalize(sun - ray);
    float nh = dot(normal, halfWay);
    if (nh <= .12)
        return 0.;
    // A metre-wide footprint still resolves a train of short crests.
    // Recover the contrast lost in the filtered slopes and keep the
    // specular streaks elongated along the crests, across the wind.
    vec2 required = (normal - halfWay / nh).xz;
    vec2 target = required - (1. + .57 * flicker) * slope;
    vec2 error = vec2(dot(target, wind), dot(target, vec2(-wind.y, wind.x)));
    vec2 sigma = roughness * (vec2(1.13, .85) + vec2(.08, .036) * flicker);
    vec2 q = error / sigma;
    float radius = dot(q, q);
    // Isolated overhead sun flecks have a narrow core. At grazing
    // angles the same energy spreads along a continuous solar track.
    float overhead = smoothstep(.07, .52, sunY);
    // Short unresolved ripples give the central path a sparkling core.
    // Preserve their variance in the broader lower-energy tail.
    float core = mix(.84, .61, overhead);
    vec2 variance = mix(vec2(.47,3.78),vec2(.25,2.17),overhead);
    float density = dot(vec2(core, 1. - core), exp(-.5 * radius / variance) / variance);
    float nh2 = nh * nh;
    float distribution = density / (TAU * sigma.x * sigma.y * nh2 * nh2);
    float g = roughness * roughness;
    float mask = sunY / ((sunY + sqrt(sunY * sunY + g)) * (grazing + sqrt(grazing * grazing + g)));
    // Empirical compensation for sparse glints off the mirror direction.
    // The unresolved peak in the middle of the sun path keeps its energy.
    float wings = 1. + 3.1 * flicker * smoothstep(.063, .39, length(required));
    return PI * waterFresnel(clamp(-dot(ray, halfWay), .0, 1.)) * distribution * mask * wings;
}

vec3 streamRadiance(vec3 surface,vec2 offset,float heightM,float footprint,float beam) {
    // Keep the hillside visible through the wet bed. Rain feeds the
    // rivulet and brings broken threads of white water over the stones.
    float rain=weatherRain();
    mat3 axes=tangentToEarth();
    vec3 p=seaPoint(axes,offset,groundNormal(offset).y)+axes[1]*heightM;
    vec3 flow=axes[1]*(frame.wind.w*(.65+1.2*rain));
    float stones=surfaceGrain(p,axes[1],64.,footprint).w;
    float chop=surfaceGrain(p+flow,axes[1],16.,footprint).w;
    float ripple=smoothstep(.0,.81,stones+.57*chop);
    vec3 light=surfaceSky(heightM,offset);
    vec3 direct=beamLight(heightM*.001)*(beam*max(.0,beamDirection().y));
    vec3 foam=(light+direct)*(.021+.31*rain)*ripple;
    return surface*(.58-.32*rain)+light*vec3(.092,.128,.174)+foam;
}

// Damp substrate bridges a small registration difference between imagery
// and the vector coastline. Keep roads, grass and plantings above the bank.
vec3 wetBank(vec3 surface, vec3 photo, vec3 normal, vec2 offset, vec4 land, float heightM, float footprint,
             float coast, float lit) {
    float weight = (1. - land.r) * (1. - land.b) * smoothstep(.012, .29, -coast);
    if (weight <= .0)
        return surface;
    mat3 axes = tangentToEarth();
    vec3 p = seaPoint(axes, offset, normal.y);
    float grain = capillary(p, axes, 64., footprint).z;
    float wet = smoothstep(.08, .43, -coast + .17 * grain);
    float solar = dot(normal, beamDirection());
    vec3 sky = surfaceSky(heightM,offset);
    vec3 direct = beamLightAt(heightM * .001, solar);
    vec3 light = sky * vec3(1.38, 1.22, 1.) + direct * (max(0., solar) * lit);
    vec3 silt = mix(vec3(.098, .087, .074), vec3(.219, .186, .126), smoothstep(.014, .25, photo.r));
    vec3 bank = silt * light * ((1. - .54 * wet) * (1. + .51 * grain)) + sky * (.042 * wet);
    return mix(surface, bank, .70 * weight);
}

// A family of short-lived circular wave packets. A cell is a few
// decimetres across; the envelope vanishes before reaching its edge.
vec2 impacts(vec2 st, float t, float pixel) {
    vec2 key = floor(st);
    float phase = hash12(key);
    float age = fract(t + phase);
    vec2 centre = .5 + .27 * (vec2(hash12(key + 17.), hash12(key - 8.)) - .5);
    vec2 delta = fract(st) - centre;
    float d = length(delta);
    float front = d - .35 * age;
    float packet = exp(-560. * front * front) * (1. - age) * smoothstep(.0, .08, age);
    return (delta / max(.01, d)) * packet * cos(112. * front) * (1. - smoothstep(.009, .045, pixel));
}

// The local elevation maps are also the horizon for lakes. Find the first
// ridge pierced by the reflected ray, allowing a soft edge for subpixel
// ripples. Filter the corresponding orthophoto over the same cone.
vec3 lakeReflection(vec3 sky, vec3 reflected, vec2 angle, float heightM, float roughness,
                    float distanceM, vec3 daylight, float city) {
    bool localBay = city > .0;
    vec2 point = localBay ? bayPosition(angle) : chartLocation(angle);
    float reach = (localBay ? city : alpsWeight(point)) * (1. - smoothstep(2500., 6500., distanceM));
    if (reach <= .0 || reflected.y > .72)
        return sky;
    float scale = localBay ? frame.bay.z : frame.grid.z;
    vec2 stepXZ = reflected.xz * vec2(scale * frame.world.y / max(.08, frame.globe.x), 1.);
    float spread = .017 + 1.35 * roughness;
    float hit = 0., path = 0.;
    float span = localBay ? baySpan : frame.world.x;
    float distance = localBay ? 18. : 350.;
    for (int i = 0; i < 6; i++) {
        vec2 probe = point + stepXZ * distance;
        vec2 uv = .5 + probe / span;
        float height;
        if (localBay) {
            // Bare-earth lidar omits the trees sheltering a park pond.
            vec2 cover = textureLod(sampler2D(groundMask, bayLinear), uv, .36 * float(i)).rg;
            height = bayHeight(probe, .28 * float(i));
            height += 9. * smoothstep(.29, .87, cover.g) * (1. - cover.r);
        } else {
            height = heightAt(heights, uv, .45 * float(i));
        }
        float elevation = (height - heightM) / distance;
        float occluded = smoothstep(-spread, spread, elevation - reflected.y) *
                         smoothstep(.0, .03, elevation);
        float fraction = (1. - hit) * occluded;
        path += fraction * distance;
        hit += fraction;
        distance *= 2.;
    }
    if (hit < .01)
        return sky;
    path /= hit;
    vec2 uv = .5 + (point + stepXZ * path) / span;
    float resolution = localBay ? 8192. : frame.world.z;
    float lod = log2(max(1., roughness * path * resolution / span));
    vec3 land = localBay ? textureLod(sampler2D(bayPhoto, bayLinear), uv, lod).rgb :
                           textureLod(satellite, uv, lod).rgb;
    vec3 rock = .50 * land + .38 * sqrt(land) + vec3(.016, .015, .013);
    return mix(sky, rock * daylight, reach * hit * exp(-.000085 * path));
}

// Resolved slopes and the two convergence signals share the same
// periodic coordinates. The broad group survives the finest wave bands.
struct WavePatch {
    vec2 slope;
    float crest;
    float fold;
    float memory;
    float group;
};
WavePatch waveBands(vec2 mt, vec3 weights, float pool, vec2 current, vec2 chop) {
    vec4 swell = longWaves(mt, waveBandsCount);
    vec4 a = swell * weights.x;
    vec4 b = vec4(0.), c = vec4(0.);
    if (weights.y > 0.)
        b = seaSample(mt, 1, waveBandsCount) * weights.y;
    if (weights.z > 0.)
        c = seaSample(mt + .000064 * pool * chop, 2, waveBandsCount) * weights.z;
    // Short gravity waves return from banks and cross the wind
    // sea. The quarter turn is an integer lattice transform, so
    // there is no phase jump when the Mercator origin advances.
    if (pool > .05 && weights.y > .0) {
        vec2 other = vec2(-mt.y, mt.x) + vec2(.353, .713);
        other += (.83 * current + .17 * chop) * .0013;
        vec4 crossed = seaSample(other, 1, waveBandsCount);
        b += vec4(crossed.y, -crossed.x, crossed.zw) * (weights.y * pool * 1.22);
    }
    float fold = a.z + .87 * b.z + .41 * c.z;
    float crest = .68 * longWaves(mt, 0).x * weights.x + .91 * fold;
    return WavePatch(a.xy + b.xy + c.xy, crest, fold, a.w + b.w + c.w, swell.z);
}

struct Seafloor {
    float path;
    float weight;
    vec2 grade;
    float optical;
};
vec3 planetWater(vec3 photo, vec3 normal, vec3 ray, vec2 offset, float heightM, float rangeM, float footprint,
                 float coverage, float lit, float coastal, float shelter, vec2 angle, float city, Seafloor seafloor) {
    float sunY = dot(normal, frame.sun.xyz);
    vec3 sky = skyAt(sunY);
    float beamY = dot(normal,beamDirection());
    vec3 light = beamLightAt(max(.0, heightM) * .001, beamY);
    // A broad land fraction identifies enclosed basins within the Bay
    // chart. For example the park ponds and the open beach are both west
    // of the bridge but only the beach has open-water fetch.
    float shelf = 0., pond = 0.;
    vec2 chart=vec2(0.);
    vec3 shore=vec3(895.,64.,0.);
    float zone=0.;
    float stacks=0.;
    float passage=1.;
    if (city > .0) {
        chart=bayPosition(angle);
        vec2 st = chart / baySpan + .5;
        if (hasCoast()) {
            shore=shoreAt(chart);
            vec2 inset=surveyUV(chart);
            if (inSurvey(inset)) {
                vec4 rock=surveyAt(inset,surveyLevel(rangeM));
                stacks=rock.w;
                shore=exposedShore(shore,rock);
            }
            shelter=mix(shelter,waveShelter(shelter,shore),city);
            zone=surfZone(shore)*city*frame.ocean.x;
            passage=mix(1.,smoothstep(.18,.59,shore.z),city);
        }
        float wet = textureLod(sampler2D(groundMask, bayLinear), st, 6.65).r;
        shelf = city * (1. - smoothstep(.32, .99, wet));
        pond = city * (1. - smoothstep(.18, .53, wet));
        shelter = mix(shelter, 1., pond);
    }
    float lakeCover=0.;
    uint waterColor=0u;
    if(frame.site.w==4. && coverage>.01 && rangeM<12500.)
        lakeCover=coverage*(1.-smoothstep(.17,1.2,abs(heightM-lakeLevel(angle,waterColor))));
    float extent=smoothstep(142.,1040.,float(waterColor>>24)*6.);
    pond=max(pond,lakeCover);
    shelter=max(shelter,pond);
    // A sheltered bank carries leaf litter and silt. Open-water surf
    // and its shore-parallel foam streaks would form false contours.
    coastal*=1.-pond;
    float maritime = (1. - smoothstep(1., 24., heightM))*(1.-pond);
    float inland = (1. - city) * coverage * atlas.water.y*(1.-pond);
    float river = max(inland, (1. - city) * maritime * shelter);
    float pool = max(1. - maritime, max(shelter, .71 * inland));
    float oceanic = maritime * (1. - shelter) * (1. - .86 * inland);
    float bedDepth=max(.0,seafloor.path)/max(.0001,seafloor.weight);
    float bedWeight=maritime*seafloor.weight*(1.-city)*(1.-inland);
    vec2 bedSlope=seafloor.grade/max(.0001,seafloor.weight);
    float optical=seafloor.optical/max(.0001,seafloor.weight);
    // Distant banks are not breaking beaches. Retain some capillary
    // movement but lose the open-ocean chop in these sheltered flats.
    float bank=seafloor.optical*(1.-smoothstep(1.5,9.,bedDepth));
    float steepBed=smoothstep(.052,.22,length(bedSlope));
    float storm = weatherRain();
    vec2 wind = seaWind();
    float speed = length(wind);
    vec2 dir = wind / speed;
    float gale = smoothstep(10., 24., speed);
    float grazing = clamp(-dot(ray, normal), .0, 1.);

    // The projected water footprint may be hundreds of metres long but
    // only one metre wide. Preserve that lateral structure at low angles.
    float width = rangeM * (2. * frame.upTan.w / frame.viewport.y);
    float pixel = min(footprint, width * 1.62);
    // A river seen from a low bank is strongly foreshortened. The
    // shortest waves lose phase within a pixel well before the larger
    // cross-wind groups. Filter their slopes over a longer footprint,
    // bounded to retain the narrow cross-view features.
    float across = min(max(footprint, width), width * 18.);
    float shortPixel = mix(pixel, max(pixel, sqrt(max(width * across, 0.)) * 1.37),
                           max(river, .67 * pool));
    float attenuate = mix(1., 1. - .46 * smoothstep(.031,.39,shortPixel), river);
    float breakup = (1. - smoothstep(15000., 36000., rangeM)) * (1. - smoothstep(9., 39., pixel));
    mat3 axes = tangentToEarth();
    vec3 p = seaPoint(axes, offset, normal.y);
    vec2 travel = cloudTravel();
    vec3 flow = axes * vec3(travel.x, 0., travel.y);
    vec3 current = capillary(p - .032 * flow, axes, 8192., pixel);
    float patches = clamp(.58 * current.z + .48 * dot(current.xy, dir), -.62, .62);
    float gust = 1. + .51 * patches;
    float fetch = clamp(.17 + .071 * speed, .23, 1.38) * gust;
    // Each unresolved band transfers variance to the reflected lobe.
    vec3 resolved = (1. - smoothstep(vec3(1.4, .16, .012), vec3(19., 2.2, .23),
                                    vec3(pixel, mix(pixel,shortPixel,.58), shortPixel))) * breakup;
    float openWind=1.;
    if(pond>.001 && rangeM<2800.)
        openWind=mix(lakeWind(angle,chart,city,dir,p,flow,axes),1.,smoothstep(1100.,2800.,rangeM));
    float lakeWindScale=(.098+.152*smoothstep(1.,13.,speed)+.31*gale)*(.45+.83*openWind);
    lakeWindScale=mix(lakeWindScale,.19+.42*openWind,extent);
    float windScale = mix(1., lakeWindScale, pond);
    float sand = openBeach(chart,shore) * city * (1.-stacks);
    float flats = sand * (1. - smoothstep(.0, 12., shore.x));
    windScale *= 1. - .72 * flats;
    // Approximate the Cox–Munk mean square slope at 12.4 m wind height,
    // using 1.03 times the 10 m wind. The lobe uses variance per axis.
    float sigma = sqrt(.00150 + .00264 * min(28.,speed)) * (1. - .31 * pool) * gust * windScale;
    // Even at a sub-centimetre footprint the last band leaves capillaries
    // unresolved. Bound the tail for a highly polished sheltered basin.
    float lost = 1. - dot(resolved * resolved, vec3(.225, .34, .285));
    lost=mix(lost,1.-.09*resolved.y*resolved.y-.67*resolved.z*resolved.z,pond);
    float roughness = sqrt(mix(.00018,.000002,pond) + sigma * sigma * lost);
    // At grazing angles one pixel covers a very long strip of water
    // along the view, but still separates many capillaries across it.
    float crossPixel=min(shortPixel,1.52*pixel);
    float shortBand=1.-smoothstep(.015,.23,crossPixel);
    resolved.z=mix(resolved.z,shortBand*breakup,pond);
    float spray = 0.;
    vec2 slope = vec2(0.);
    float crest = 0.;
    float turbulent = 0., aeration = 0.;
    float streak = 0.;
    float whitecaps = 0.;
    if (breakup > .001) {
        vec2 mt = mercatorOffset(angle);
        vec3 chop = capillary(p - flow * .29, axes, 512., pixel);
        vec3 ripple = vec3(.0);
        if (shortPixel < 1.8) {
            vec3 push = axes * vec3(chop.x, 0., chop.y);
            ripple = capillary(p + push * .43 - flow * .115, axes, 64., shortPixel) *
                     (1. - smoothstep(.55, 1.8, shortPixel));
            if (shortPixel < .25) {
                vec3 fine = capillary(p + push * .06 - flow * .043, axes, 8., shortPixel);
                ripple += (.76 + .51 * storm) * (1. - smoothstep(.06, .25, shortPixel)) * fine;
            }
        }
        streak = .17 * chop.z + .10 * dot(chop.xy, dir);
        float wave = frame.ocean.x;
        float fold = 0., memory = 0.;
        if (wave > 0.) {
            vec3 weights = seaWeights(pool, coastal) * resolved;
            weights.xy *= vec2(1. - .90 * zone, 1. - .45 * zone);
            weights.yz *= gust * vec2(1. + .16 * pool, 1. + .20 * pool);
            // The wavelength at the spectral peak shrinks with fetch.
            // Keep the shortest band moving while removing ocean chop.
            weights.yz*=mix(vec2(1.),vec2(.064+.39*openWind*gale+.44*extent,2.12),pond);
            WavePatch patchData = waveBands(mt, weights, pool, current.xy, chop.xy);
            slope = wave * patchData.slope;
            crest = wave * patchData.crest;
            memory = patchData.memory;
            fold = patchData.fold;
            // Individual breakers vanish at altitude. Their fractional
            // coverage still tracks the slower groups of converging waves.
            float group = patchData.group + .13 * chop.z + .15 * patches;
            whitecaps = wave * smoothstep(.09, .24, group) * smoothstep(.38, 2.8, pixel);
        }
        if (wave < 1.) {
            vec3 simple = seaSwell(p, axes, wind, rangeM);
            slope += (1. - wave) * simple.xy * oceanic;
            crest += (1. - wave) * simple.z * oceanic;
        }
        vec2 fine = (.091 - .066 * pool) * chop.xy + (.152 + .024 * pool) * ripple.xy * attenuate;
        if (pond>.0 && crossPixel<.18) {
            vec3 skin=capillary(p-.052*flow,axes,8.,crossPixel);
            float flecks=1.-smoothstep(.015,.18,crossPixel);
            vec2 lakeFine=.004*chop.xy+.161*ripple.xy+.345*skin.xy*flecks;
            fine=mix(fine,lakeFine,pond*(1.-smoothstep(.124,.18,crossPixel)));
        }
        fine += (.38+.27*pond) * dir * dot(fine, dir);
        slope += fine * fetch * breakup;
        // Small breaking waves in river channels are visible against
        // a smooth, bright overcast. Give their crests a shorter face.
        slope *= windScale * (1. + river * (.19 + .6 * clamp(fold, -.25, .62)));
        crest *= 1.-.91*pond;
        float time = frame.wind.w;
        if (storm > .001 && pixel < .045) {
            vec2 coord = mt * 5107.;
            slope += .143 * storm * (impacts(coord, time * 1.78, pixel) +
                                    impacts(mt * 7483. + .36, time * 2.25, pixel));
        }
        // Horizontal convergence raises fresh whitecaps at sharp crests.
        // Wind-advected filaments break them up on either side of the peak.
        float force = smoothstep(4., 22., speed);
        float exposed = mix(oceanic, .18 + .42 * (1. - pool), river);
        float brash = .17 * chop.z + .099 * ripple.z + .03 * ripple.x;
        float breaking = fold + .09 * clamp(crest, -.8, 1.6) + brash;
        turbulent = wave * smoothstep(.15, .74, breaking) * exposed;
        float onset = mix(.431, .252, force) + .039 * pool;
        spray = wave * smoothstep(onset, onset + .27, breaking) *
                smoothstep(3., 10., speed) * (1. - .84 * pool);
        if (force > .01 && wave > 0. && exposed > .02) {
            // The bright leading edge tears into a thin, aerated film.
            // Curled streaks and open cells move at the drift speed, well
            // below the phase velocity of the crest that left them.
            vec3 push = axes * vec3(slope.x, 0., slope.y);
            vec3 drift = p - flow * .065;
            vec4 wash = vapor((drift + .71*push) / 32.);
            vec3 filmPoint = drift + .19*push + 1.04*(wash.arg - .5);
            vec3 froth = capillary(filmPoint, axes, 32., pixel * .45);
            float tissue = .52*froth.z + .23*ripple.z - .11*chop.z + .51*(wash.a-.5);
            float holes = smoothstep(-.21, .16, tissue + .13*froth.x);
            float tail = smoothstep(-.029, .090, memory + .035*chop.z - .009*ripple.z);
            float film = 1. - smoothstep(.006, .136, abs(froth.z + .17*ripple.z));
            float torn = smoothstep(.26,.73, wash.g + .12*froth.x + .16*ripple.z);
            float lace = (.49*holes + .51*film) * (.51+.67*torn);
            if (pixel < .47) {
                // A second, finer sheet pulls apart at the edges. Fade
                // the narrow contours before they alias in a moving view.
                vec4 curl = vapor((filmPoint + .08*push + .068*froth) / 4.);
                float cell = abs(.81*curl.g + .19*curl.r - .47);
                float line = 1. - smoothstep(.012,.068+pixel*.18,cell);
                float skin = smoothstep(.36,.72,curl.r + .21*(curl.b-.5));
                float detail = 1.-smoothstep(.042,.47,pixel);
                lace = mix(lace,lace*(.32+.8*skin) + .59*line*torn,detail);
                holes += detail*(.35*(skin-.5) + .19*line);
            }
            aeration = force*exposed*tail*(.18+.63*gale)*(.54+.46*torn);
            float residue = wave * exposed * force * tail * (.075 + .32 * gale) * lace;
            spray *= clamp(.47 + .59*tissue + .33*holes + .22*torn, .09, 1.);
            spray += residue;
            float channel = wave * river * smoothstep(6., 15., speed);
            spray += channel * (.06 + .23 * tail) * film * smoothstep(.07, .39, breaking);
        }
        if (zone>.001 && shore.x > -31.) {
            // Reorient the local slope along the smoothed shore normal.
            // The analytic bore shares the exact vertex clock. Only the
            // thin foam trailing the moving front needs sub-metre detail.
            Breaker surf=breaker(chart, shore);
            vec2 e=vec2(6.,.0);
            vec2 grad=vec2(shoreAt(chart+e).x-shoreAt(chart-e).x,
                           shoreAt(chart+e.yx).x-shoreAt(chart-e.yx).x);
            grad /= max(1., length(grad));
            grad = mix(grad,vec2(-.999,.051),headlandWaves(chart));
            float span=zone*smoothstep(.0,6.,shore.x);
            slope+=grad*(surf.gradient*span);
            crest+=surf.height*span;
            vec3 foam = beachFoam(chart, shore, grad, surf, sand, pixel);
            spray = mix(spray,max(spray,foam.x),zone);
            aeration += zone*foam.y;
            if (stacks>.001 && shore.x<13.) {
                float rebound=1.-smoothstep(.0,11.,shore.x);
                float rising=clamp(.51+.59*chop.z+.44*crest+.45*ripple.x,.0,1.);
                float splash=stacks*rebound*rising;
                spray=mix(spray,.91,splash);
                aeration+=splash;
            }
            slope += grad*(zone*foam.z);
        }
        if (bedWeight>.01 && bedDepth<7. && wave>.0) {
            // Shallow-water speed is proportional to sqrt(depth).
            // Integrate along a mild beach profile, with the local
            // seafloor normal steering the shorter crests around rocks.
            float energy=wave*bedWeight*oceanic*(.43+.57*smoothstep(.7,10.,speed));
            energy*=mix(1.,.025+.29*smoothstep(.029,.12,length(bedSlope)),optical);
            float t0=(sqrt(.24+bedDepth)-.49)*11.7;
            float phi=time+t0+.8*current.x+.36*chop.z;
            float front=.66*cos(.857*phi+.64*current.z)+.34*cos(.624*phi+.82*current.x);
            float breaker=smoothstep(.061,.79,front+.17*chop.x);
            float trailing=smoothstep(.0,.84,cos(.857*phi-1.17)+.24*ripple.x);
            float shallows=1.-smoothstep(.55+gale,2.17+2.*gale,bedDepth);
            float fizz=clamp(.76+.61*ripple.z+.32*chop.z,.12,1.);
            float dissipate=energy*shallows*fizz;
            spray+=dissipate*(.096+.82*breaker+.19*trailing);
            aeration+=energy*(.54+.51*fizz)*(.52+.48*breaker)*(1.-smoothstep(.6,4.,bedDepth));
            vec2 axis=bedSlope/max(.031,length(bedSlope));
            float shoaling=energy*(1.-smoothstep(2.,6.,bedDepth));
            slope+=axis*shoaling*(.086*front-.113*breaker+.025*ripple.z);
        }
        if (coastal > .0 && zone < 1.) {
            coastal *= 1.-.79*bank;
            float pulse = .5 + .5 * cos(36. * coastal + 1.8 * time + chop.z * 3.7 + ripple.z * 1.7);
            float foam = smoothstep(.009, .14, coastal) * (.18 + .68 * smoothstep(.41, .97, pulse + brash));
            spray += foam * mix(.016, 1., oceanic) * (1. - .97 * inland) * passage * (1. - zone);
        }
    }
    if (bank > 0.) {
        // The sandbank blocks incident swell. Capillaries remain but
        // a travelling deep-water trough no longer cuts across the bed.
        float smoothWater = bank*(.84-.55*gale);
        crest *= 1.-smoothWater;
        spray *= 1.-.91*smoothWater;
        aeration *= 1.-.88*smoothWater;
        slope *= 1.-smoothWater;
        roughness *= 1.-.55*smoothWater;
        sigma *= 1.-.55*smoothWater;
    }
    vec3 n = visibleWaterNormal(normal,ray,grazing,slope,sigma);
    float view = clamp(-dot(ray, n), .0, 1.);
    float fresnel = waterFresnel(view);
    // For a wide footprint integrate the rapidly changing grazing lobe
    // on both sides of the mean instead of reflecting a single flat sky.
    float widthF = min(.72 * roughness, .75 * view);
    fresnel = .5 * fresnel + .25 * (waterFresnel(view - widthF) + waterFresnel(min(1., view + widthF)));
    vec3 reflected = reflect(ray, n);
    float transmission;
    vec3 reflection = waterSky(reflected, normal, offset, heightM, sky, light, sunY, rangeM,
                               roughness, transmission);
    if ((heightM > 32. && frame.grid.w > 0.) || (heightM > 2. && city > .0)) {
        vec3 daylight = sky * vec3(1.44, 1.33, 1.16) + light * (transmission * (.17 + .33 * max(.0, beamY)));
        reflection = lakeReflection(reflection, reflected, angle, heightM, roughness, rangeM, daylight, city);
    }
    if (coverage > .01 && rangeM < 9000.) {
        // A reflection at our feet sees almost the full deflection of
        // the wave. Farther out, the eye-to-wave leg consumes more of
        // the path length before the ray reaches the reflected facade.
        float near = 1. - smoothstep(21.,254.,rangeM);
        float parallax = mix(.35+.32*(1.-grazing),.91,near);
        parallax *= 1. - .54 * smoothstep(.0,.44,coastal);
        float weight = coverage * (1. - smoothstep(4700., 9000., rangeM));
        reflection = vectorReflection(reflection, ray, reflected, heightM, roughness, parallax, weight, pond);
    }

    // Aerial mosaics cross seasons and tides at hard tile boundaries.
    // Use the chart estimate in mapped channels and a continuous current
    // field to transport the finer variation across those boundaries.
    float sediment = smoothstep(-.018, .038, photo.g - photo.b);
    float channelSilt = atlas.water.y > 0. ? .08 + .79 * atlas.water.z : .26;
    // Wind resuspends fine sediment in the tidal rivers. A deep offshore
    // swell should not give open water the colour of a muddy channel.
    channelSilt += .22 * inland * smoothstep(5.,16.,speed) * (1. - channelSilt);
    float regional = mix(channelSilt, .50 * shelter + .13 + .35 * shelf, city);
    sediment = mix(sediment, mix(regional,.81,pond), coverage);
    float plume = (.25 + .23 * river) * current.z + .15 * current.x + river * streak;
    sediment = clamp(sediment + plume + .36 * coastal, .0, 1.);
    vec3 deep = mix(vec3(.014, .039, .054), vec3(.046, .078, .062), sediment);
    vec3 lake = mix(vec3(.013, .049, .055), vec3(.045, .065, .034), sediment);
    vec3 streamBed = mix(vec3(.020, .043, .053), vec3(.097, .078, .041), sediment);
    float measured=maritime*(1.-inland)*(1.-city);
    if(measured>.001 && measuredOcean()) {
        float mip=max(0.,log2(max(.0001,pixel/9780.)));
        vec4 column=waterColumn(mapUV(angle),mip);
        vec3 salt = marineAlbedo(column,photo,1.,current.z+.36*current.x);
        if (bedWeight>0.) {
            // Path to the bottom and back through the refracted viewing
            // and solar rays. Diffuse light reaches the sand even when
            // a cloud covers the sun. Red vanishes within a few metres.
            vec2 mu=clamp(vec2(view,beamY),0.,1.);
            vec2 inverseCos=inversesqrt(.4375+.5625*mu*mu);
            float path=dot(inverseCos,vec2(1.))*max(.65,bedDepth+.22*crest);
            float haze=smoothstep(.012,.076,column.g);
            vec3 extinction=mix(vec3(.212,.088,.078),vec3(.41,.18,.27),haze);
            vec3 substrate=mix(vec3(.636,.551,.409),vec3(.08,.105,.079),steepBed);
            float detritus=smoothstep(.16,.75,photo.g)*smoothstep(.14,.52,photo.r);
            vec3 bottom=substrate*(.89+.34*current.z+.11*detritus);
            vec3 optics=exp(-path*extinction);
            vec3 shallow=mix(column.rgb,bottom,optics);
            if (optical>0.) {
                // Preserve the regional water colour in deep channels.
                // Where only a relative light path is available, allow
                // the visible sand to contribute with the viewing angle.
                float clear=smoothstep(.092,.188,column.b);
                vec3 decay=mix(vec3(.51,.268,.235),vec3(.39,.112,.091),clear);
                vec3 reflectance=mix(vec3(.59,.561,.53),vec3(.54,.53,.45),clear);
                reflectance *= .96 + .061*current.z + .027*patches;
                // Thin water over pale sand passes the warmer bottom tones.
                // The first decimetres should join the dry strand continuously.
                float distanceToBottom = max(.034,bedDepth+.093*crest);
                vec3 floorLight=exp(-decay*dot(inverseCos,vec2(1.))*distanceToBottom);
                vec3 openWater=min(column.rgb,mix(vec3(.014,.093,.123),vec3(.002,.025,.085),clear));
                vec3 sand=mix(openWater,reflectance,floorLight);
                float extent = (.956-.486*clear) * smoothstep(.4,2.1,bedDepth);
                vec3 traced=mix(sand,salt,smoothstep(1.9,8.,bedDepth) * (1.-extent));
                shallow=mix(shallow,traced,optical*(1.-smoothstep(26.,86.,bedDepth)));
                shallow=mix(shallow,salt,optical*smoothstep(15.,48.,bedDepth));
            }
            salt=mix(salt,shallow,bedWeight);
        }
        deep=mix(deep,salt,measured);
    }
    vec3 base = mix(mix(lake, deep, maritime), streamBed, river);
    // Tannin and phytoplankton absorb blue light. The shallow basin
    // has a warmer return than the deep, open channel nearby.
    base = mix(base,lakeTint(waterColor,extent)*(.95+.33*patches+.162*current.z),pond);
    // Height above MSL alone hardly affects the path length in deep
    // water. Long waves are read mostly through reflection. Preserve
    // colour shifts from sediment, local slope and actual entrained air.
    float steep = 1. - smoothstep(.09,.54,grazing);
    float contrast = max(max(steep,river),.36*zone)*(1.-.88*bank);
    base *= 1. + (.054+.172*contrast) * clamp(crest, -1.35, 1.9);
    base *= 1. + .19 * current.z * river;
    // The last film is optically thin enough to see sand through it.
    base = mix(base,vec3(.092,.082,.068)*(1.+.28*patches),.86*flats);
    base += vec3(.019, .078, .071) * turbulent;
    // Diffuse backscatter from a bubble plume outlives the surface film.
    base += vec3(.023,.076,.073) * aeration;
    base += vec3(.009, .025, .026) * gale * oceanic * (1. + .51 * clamp(crest, -1., 1.7));
    base += coastal * vec3(.021, .073, .064) * oceanic;
    float cover = weatherVisibility() * smoothstep(.31, .91, frame.weather.x);
    cover *= 1. - smoothstep(frame.weather.y, frame.weather.y + max(1., frame.weather.z), heightM);
    vec3 diffuse = sky * vec3(1.73, 1.41, 1.09) + cloudFill(heightM,offset);
    // Light entering a closed deck has already been spectrally mixed.
    // Do not illuminate suspended silt with the clear-sky blue twice.
    vec3 overcast = vec3(1.07,1.,.888) * dot(diffuse,photopic);
    diffuse = mix(diffuse,overcast * 1.91,cover);
    vec3 beam = light * (lit * transmission * max(0., beamY));
    vec3 body = base * (diffuse + beam);
    // Sky fill in the shallow scattering layer cools the scattered
    // sediment colour where the direct beam is occluded.
    body += diffuse * (.032 * river + .011 * pool);
    // A rough trough sees less of the sky. At a breaking crest
    // entrained air and the short light path lift the same spectrum.
    body += diffuse * pond * vec3(.004,.015,.009);
    float hollow = smoothstep(.01, .29, -crest);
    float peak = smoothstep(.02, .38, crest);
    body *= 1. + river * (.43 * peak - .32 * hollow);
    body *= 1. + oceanic * (.12+.88*contrast) * (.14 * peak - .33 * hollow);
    float bent = clamp(dot(n,beamDirection()) - beamY,-.5,.5);
    body += base * light * (lit*transmission*.33*bent*smoothstep(.0,.29,beamY));
    // Light scatters through the thin backs of waves when looking into
    // the sun. The sky behind cast shadows remains visible.
    float scatter = max(0., crest) * pow(max(0., dot(ray, beamDirection())), 5.);
    body += vec3(.030, .104, .084) * scatter * light * transmission * lit;
    vec3 result = mix(body, reflection, fresnel);
    if (beamY > -.012 && transmission * lit > .001) {
        vec3 sun = apparentDirection(max(.0,heightM)*.001,beamDirection());
        float altitude = dot(normal,sun);
        if (altitude > .0) {
            // Restrict this response to sunlit wind seas with some resolved
            // swell. Leave the distant average, breakers and the smooth
            // water over banks alone.
            float flicker = frame.celestial.z > 0. ? 0. : frame.ocean.x * oceanic;
            flicker *= (1. - .94 * bank) * (1. - .92 * zone) * smoothstep(.29, .82, altitude);
            flicker *= smoothstep(.16, .62, grazing) * smoothstep(.25, .84, pixel);
            flicker *= (1. - smoothstep(5., 27., pixel)) * smoothstep(1.8, 6.4, speed)
                       * (1. - smoothstep(11., 21., speed));
            float glint = waterGlitter(normal, ray, sun, grazing, altitude, slope, dir, roughness, flicker);
            // The night camera's shadow gain would overexpose the resolved
            // lunar track. Retain the bright core without clipping the wings.
            vec3 source = frame.celestial.z > 0. ? light * vec3(.227,.317,.356) : light;
            vec3 specular = source * (glint * transmission * lit);
            result += min(vec3(38.), specular / (1. + .85 * flicker * specular));
        }
    }
    if (pond>.02 && width<.082 && rangeM<175.) {
        // Only a few flecks share the wind drift, leaving the moving
        // surface visible underneath and washing debris into bands.
        vec4 flotsam=lakeFlotsam(angle,travel,grazing,width,openWind,heightM,extent);
        result=mix(result,flotsam.rgb*(diffuse+beam),pond*flotsam.a*(1.-snowfall()));
    }
    vec3 foam = (diffuse + beam) * vec3(.83, .87, .86) * (1. + .24 * storm);
    foam *= 1. - zone * (.13 + .18 * flats + .14 * hollow);
    float windSea = maritime * (1. - river) * (1. - .77 * pool);
    float breeze = smoothstep(4., 14., speed);
    spray *= 1.-pond;
    spray += whitecaps * windSea * breeze * (.098 + .11 * gale);
    float drift = gale * oceanic * (.003 + .039 * smoothstep(75., 850., rangeM));
    return mix(result, foam, clamp(spray * breakup + drift, 0., .97));
}
#endif
