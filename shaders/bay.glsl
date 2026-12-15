#ifndef FROG_BAY
#define FROG_BAY
#include "light.glsl"
#include "regional.glsl"
#include "materials.glsl"
#include "grass.glsl"
#include "strand.glsl"
#include "seastack.glsl"
layout(set = 0, binding = 27) uniform sampler bayAniso;
layout(set = 0, binding = 14) uniform texture2D bayPhoto;
layout(set = 0, binding = 15) uniform texture2D downTown;
layout(set = 0, binding = 16) uniform texture2D groundMask;
layout(set = 0, binding = 17) uniform texture2D streets;
layout(set = 0, binding = 31) uniform texture2D nearPhoto;
layout(set = 0, binding = 32, std140) uniform DetailIndex {
    uvec4 entries[64];
}
details;

layout(set = 0, binding = 29) uniform texture2D waterMirror;
#include "bay_street_material.glsl"

// The native 60 cm survey covers far more water than land. Each resident
// patch spans 864 m, with 32 extra texels for filtering on each side.
vec3 localImage(vec3 base, vec2 p, vec2 dx, vec2 dy, float pixels, out bool detailed) {
    detailed = false;
    vec2 address = p / 864. + 8.;
    if (pixels > 10. || min(address.x, address.y) < 0. || max(address.x, address.y) >= 16.)
        return base;
    ivec2 cell = ivec2(address);
    uint key = tableLane(details.entries[cell.y * 4 + cell.x / 4],uint(cell.x)&3u);
    uint tile = key & 255u;
    if (tile == 0u || tile > 64u)
        return base;
    vec2 uv = fract(address);
    vec4 distanceToEdge = vec4(uv.x, 1. - uv.x, uv.y, 1. - uv.y);
    vec4 masked = mix(vec4(1.), distanceToEdge, notEqual(uvec4(key) & uvec4(256, 512, 1024, 2048), uvec4(0)));
    float edge = min(min(masked.x, masked.y), min(masked.z, masked.w));
    float weight = smoothstep(.0, .092, edge) * (1. - smoothstep(3.3, 10., pixels));
    vec2 page = vec2((tile - 1u) % 8u, (tile - 1u) / 8u);
    vec2 st = (page * 1024. + 32. + uv * 960.) / 8192.;
    vec3 sharp = textureGrad(sampler2D(nearPhoto, bayAniso), st, dx / (.9 * 8192.), dy / (.9 * 8192.)).rgb;
    detailed = weight > .5;
    return mix(base, sharp, weight);
}

float hillLight(vec2 p, float h, float scale) {
    if (beamDirection().y > .84 || beamDirection().y <= .0 || scale > 80.)
        return 1.;
    float occ = 0.;
    for (int i = 0; i < 6; i++) {
        float t = 18. * exp2(float(i) * 1.34);
        float elevation = bayHeight(p + t * beamDirection().xz, max(0., float(i) - .75));
        occ = max(occ, (elevation - h - 1.) / t - beamDirection().y);
    }
    return 1. - .83 * smoothstep(.0, .048, occ);
}

// Above the two ponds and across the headland, the bright aerial pixels
// are fractured sandstone, concrete paths and low scrub. Reserve bright
// sand for the beach toe and leave the surveyed stack relief untouched.
void landsEndCover(inout vec3 albedo, inout vec3 normal, vec2 p, float h, vec2 inset,
                   vec3 photo, float lane, float footprint, float noise, float grain) {
    vec2 edge = min(inset, 1. - inset);
    float influence = smoothstep(.0, .034, min(edge.x, edge.y)) * (1. - lane);
    influence *= smoothstep(.72, 3.5, h) * (1. - smoothstep(3., 13., footprint));
    vec2 local = p - vec2(-7100., 1400.);
    influence *= smoothstep(-114., -72., local.x) * (1. - smoothstep(244., 332., local.y));
    if (influence <= .0) return;

    float large = lattice(p * .069).x;
    float mottling = large + .51 * noise + .26 * grain;
    float green = smoothstep(.024, .132, greenIndex(photo) + .047 * mottling);
    float rock = 1. - smoothstep(.57, .951, normal.y + .18 * mottling);
    float eastBank = smoothstep(9., 29., local.x + mottling * 13.);
    eastBank *= smoothstep(-22., 10., local.y) * (1. - smoothstep(84., 113., local.y));
    float brush = max(green, eastBank * .87) * (1. - rock);
    float dirt = .88 + .42 * mottling + .19 * grain;
    vec3 dry = mix(vec3(.34, .259, .172), vec3(.157, .128, .089), rock);
    vec3 scrub = mix(vec3(.078, .092, .039), vec3(.154, .148, .069), .5 + noise);
    vec3 base = mix(dry, scrub, brush) * dirt;
    if (hasScans() && footprint < .69) {
        vec2 st = abs(normal.x) > abs(normal.z) ? p.yx : p;
        if (normal.y < .63) st.y = -h;
        SurfaceScan scan = detailScan(graniteScan, st / 5.1, footprint / 5.1);
        float detail = 1. - smoothstep(.13, .69, footprint);
        base *= mix(vec3(1.), scan.color, .79 * detail);
        normal = normalize(normal + vec3(scan.slope.x, .0, -scan.slope.y) * (.57 * influence * detail));
    }
    float pale = smoothstep(.12, .47, dot(photo, vec3(.28, .52, .20)));
    albedo = mix(albedo, base, influence * (.44 + .44 * max(pale, brush)));
}


vec3 bayRadiance(vec2 p, float h, vec3 ray, float dist, float footprint, vec2 dx, vec2 dy, float beam,
                 out vec3 waterInfo, out float bayGloss, out float bayZoom) {
    bayGloss = 0.;
    bayZoom = 16.;
    vec2 uv = p / baySpan + .5;
    float lod = max(0., log2(max(.1, footprint) / 6.));
    float spacing = 6. * exp2(lod);
    vec4 mask = textureLod(sampler2D(groundMask, bayLinear), uv, lod);
    float water = smoothstep(.27, .73, mask.r);
    vec3 shore = vec3(895.,64.,0.);
    vec2 inset=surveyUV(p);
    vec4 stack=vec4(0.);
    if (inSurvey(inset)) {
        stack=surveyAt(inset,surveyLevel(dist));
        float aa=clamp(footprint*.69,.18,4.);
        water=mix(water,smoothstep(-aa,aa,stack.y),stack.w);
    }
    float beach=0.,wash=0.,film=0.;
    if (hasCoast() && h<6.8 && footprint < 21.) {
        shore=shoreAt(p);
        beach=(1.-stack.w)*openBeach(p,shore)*smoothstep(-106.,-52.,shore.x)*(1.-smoothstep(3.6,6.75,h));
        if (beach>.001 && shore.x < 18.) {
            float front=wetEdge(p,shore);
            float aa=clamp(footprint*.71,.022,4.);
            wash=smoothstep(-aa,aa,front);
            film=smoothstep(-34.,-9.,shore.x+6.1*lattice(p*.088).x);
            water=mix(water,wash,beach * (1. - smoothstep(9.,21.,footprint)));
        }
    }
    vec3 point = vec3(p.x, h, p.y);
    float lit = visibility(point, vec3(0., 1., 0.));
    vec3 rock=vec3(.0);
    if (stack.w>.0) {
        if (stack.y<58.)
            lit *= mix(1.,rockShadow(inset,h),stack.w);
        if (water<.999) {
            rock=stackLight(p,stack,footprint,lit*beam,weatherRain());
            if (stack.w>=.999) {
                waterInfo=vec3(water,lit,0.);
                return rock;
            }
        }
    }
    float coast = 0.;
    if (water > .0 && footprint < 10.)
        coast = max(0., mask.r - textureLod(sampler2D(groundMask, bayLinear), uv, 2.).r) *
                (1. - smoothstep(3., 10., footprint));
    coast = mix(coast,.58*(1.-smoothstep(.0,9.,stack.y)),stack.w);
    waterInfo = vec3(water, lit, coast);
    if (water >= .999)
        return vec3(0.);
    vec2 stepX = vec2(spacing, 0.);
    vec2 slope = vec2(bayHeight(p + stepX, lod) - bayHeight(p - stepX, lod),
                      bayHeight(p + stepX.yx, lod) - bayHeight(p - stepX.yx, lod)) /
                 (spacing * 2.);
    vec2 angle = (p-frame.bay.xy) / vec2(frame.bay.z,6371000.);
    if (h>.5)
        slope = mix(slope,regionalRelief(angle,dist,footprint*.67,vec4(h,slope,0.),true).yz,
                    smoothstep(.5,3.,h));
    vec3 n = normalize(vec3(-slope.x, 1., -slope.y));
    vec3 photo = textureGrad(sampler2D(bayPhoto, bayAniso), uv, dx / baySpan, dy / baySpan).rgb;
    // The downtown mosaic is already at native NAIP resolution.
    vec2 core = p - vec2(3000., 300.);
    float urban = 1. - smoothstep(1650., 2035., max(abs(core.x), abs(core.y)));
    if (urban < 1.) {
        bool detailed;
        photo = localImage(photo,p,dx,dy,footprint,detailed);
        photo = regionalPhoto(angle,dist,footprint,photo,detailed ? 18 : 16,bayZoom);
    }
    if (urban > 0.) {
        vec3 detail =
            textureGrad(sampler2D(downTown, bayAniso), core / 4096. + .5, dx / 4096., dy / 4096.).rgb;
        photo = mix(photo, detail, urban);
        bayZoom = mix(bayZoom, 16., urban);
    }
    vec2 data = textureLod(sampler2D(streets, bayLinear), uv, lod + .85*smoothstep(.62,1.8,footprint)).rg;
    float distEdge = data.r * 25.5 - 12.8;
    float width = data.g * 25.5;
    float road = smoothstep(-max(.42, footprint * .5), max(.42, footprint * .5), distEdge);
    road *= 1. - smoothstep(3., 14., footprint);
    float noise = lattice(p * .24).x;
    float grain = lattice(p * 2.54).x * (1. - smoothstep(.12, .81, footprint));
    vec3 albedo = photo * .96 + vec3(.014, .013, .010);
    // The ortho contains static shadows. Lift them before dynamic sunlight
    // and preserve fine high-frequency detail through the material blend.
    albedo += vec3(.023, .022, .018) * exp(-dot(photo, vec3(3.)));
    albedo *= 1. + (.074 * noise + .13 * grain) * (1. - smoothstep(.9, 5., footprint));
    float grass = mask.g * (1. - smoothstep(2., 36., footprint));
    albedo = mix(albedo, albedo * vec3(.80, .92, .76) + vec3(.007, .023, .003), grass);
    if (dist < 112. && footprint < .62 && h > .55) {
        vec2 mt = mercatorOffset((p - frame.bay.xy) / vec2(frame.bay.z, 6371000.));
        Habitat habitat=bayGrass(photo,mask.rgb,distEdge,width);
        albedo=grassFloor(albedo,mt,habitat,dist,footprint,rockMap);
        albedo=fieldScan(albedo,mt,habitat.wood,habitat.cover,footprint);
    }
    if (road > .0) {
        vec3 asphalt = vec3(.106, .102, .097) * (1. + .09 * noise + .145 * grain);
        if(hasScans() && footprint<.34){
            SurfaceScan a=detailScan(asphaltScan,p*.5,footprint*.5);
            asphalt*=mix(vec3(1.),a.color*(1.+.48*dot(a.slope,beamDirection().xz)),.78*(1.-smoothstep(.04,.34,footprint)));
        }
        float shoulder = 1. - smoothstep(.09, .49 + footprint, abs(distEdge - .47));
        float divider = 1. - smoothstep(.045, .17 + footprint * .46, abs(width - distEdge));
        asphalt += vec3(.31, .31, .285) * shoulder * .42;
        asphalt += vec3(.50, .365, .116) * divider * smoothstep(4.6, 6., width) * .65;
        albedo = mix(albedo, asphalt, road * .79);
    }
    if(beach>.001){
        float exposed=beach*(1.-road)*(1.-smoothstep(.04,.41,grass));
        float pixel=min(footprint,dist*(3.13*frame.upTan.w/frame.viewport.y));
        strandSurface(albedo,n,p,film,pixel,exposed,noise,grain);
    }
    if (inSurvey(inset) && stack.w < 1. && h > .72 && footprint < 13.)
        landsEndCover(albedo, n, p, h, inset, photo, road, footprint, noise, grain);
    float ao = 1. - .58 * mask.b;
    float direct = max(0., dot(n, beamDirection()));
    if (lit > .0)
        lit *= hillLight(p, h, footprint) * beam;
    vec3 sky = surfaceSky(h,ray.xz*dist) * vec3(1.39, 1.22, 1.);
    vec3 sun = beamLight(.001 * h);
    vec3 light = sky * ao + sun * direct * lit;
    float wet=weatherRain();
    vec3 result = albedo * light;
    if (n.y<.96 && h>.21 && h<92. && footprint<13. && road<1. && hasCoast()) {
        vec3 cliff=shoreAt(p);
        float coastSlope=(1.-smoothstep(.69,.96,n.y))*smoothstep(-197.,-45.,cliff.x);
        coastSlope*=(1.-road)*(1.-smoothstep(6.,13.,footprint))*smoothstep(.21,1.52,h);
        if (coastSlope>.0) {
            float exposure=clamp(.74+.25*noise+.17*grain,.31,.94);
            vec3 stone=rockRadiance(p,h,n,footprint,lit,wet,exposure,.0);
            result=mix(result,stone,.92*coastSlope);
        }
    }
    if (beach*film>.002) {
        vec3 wetNormal=normalize(n+vec3(.019*noise,1.1,.012*grain));
        float facing=clamp(-dot(wetNormal,ray),.0,1.);
        vec3 r=reflect(ray,wetNormal);
        float reflection=.038+.88*pow(1.-facing,5.);
        float gloss=film*beach*(.77+.12*wash+.14*grain+.12*noise);
        vec4 vault=skyReflection(r,.064,2.);
        vec4 cloud=skyReflection(r,.064,1.)*weatherVisibility();
        vec3 source=vault.rgb*(1.-cloud.a)+cloud.rgb;
        float glitter=pow(max(0.,dot(r,beamDirection())),248.);
        result=mix(result,source+sun*lit*glitter*2.6,gloss*reflection);
    }
    if(wet>0.) {
        float sheen=wet*(.13+.66*road)*(.15+pow(1.-clamp(abs(ray.y),0.,1.),4.));
        result*=1.-wet*(.12+.35*road);
        result+=sheen*surfaceSky(h,ray.xz*dist)*(.52+grain*.31+noise*.34);
    }
    vec3 lampGain;
    bayStreetLight(result,road,lampGain,bayGloss,p,dx,dy,n,ray,dist,footprint,sky,sun,lit,ao,wet,mask.b);
    if(snowfall()>0.)
        result=freshSnow(result,fract(p/4096.),footprint,n.y,road,lit,h);
    if (frame.sun.y < .06) {
        float night = 1. - smoothstep(-.12, .06, frame.sun.y);
        // Inferred streetlights are spaced along actual street polylines.
        // Preserve illumination at a distance as individual pools merge.
        float lamp = 1. - mask.a;
        float led = smoothstep(.34, .72, lattice(p * .0043).x);
        vec3 tint = mix(vec3(1., .52, .21), vec3(.76, .84, 1.), led);
        vec3 pool = tint * lamp * (.084 + .58 * lamp * lamp * lamp) * (.61 + .39 * road);
        result += night * lampGain * (pool + vec3(.009, .005, .002) * road + vec3(.012, .007, .004) * mask.b);
    }
    return mix(result,rock,stack.w);
}
#endif
