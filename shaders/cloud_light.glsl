#ifndef FROG_CLOUD_LIGHT
#define FROG_CLOUD_LIGHT
#include "cloud_scud.glsl"
#include "night_radiance.glsl"

// Use the emitting neighbourhood below the observed cloud, including
// for a low, broken layer seen from above. The footprint broadens with
// height. Both the downward glow and its reflection follow the bank.
vec3 cloudGlow(vec3 ray, float rangeM, float height, float base) {
    if (frame.sun.y >= .01 || height > 9400.)
        return vec3(0.);
    float h = max(.0,height);
    vec2 angle = angularDelta(groundNormal(ray.xz*rangeM));
    float regional = urbanEmission(ray,rangeM,.6 + .00027*h);
    float local = localRadiance(regional,angle,480.+1.18*h);
    float energy = mix(1.-exp(-.72*local),regional,.18+.82*smoothstep(1500.,4800.,h));
    float dusk = 1.-smoothstep(-.15,.01,frame.sun.y);
    float loss = exp(-.00028*h-.0009*max(.0,h-base));
    return vec3(.058,.043,.035) * (dusk * energy * loss);
}

// Phase functions in units of the isotropic phase. Use (1-g)^2 near
// the solar direction to keep the forward peak numerically stable.
float phase(float mu, float g) {
    float d = (1.-g)*(1.-g) + 2.*g*(1.-mu);
    return (1.-g*g)/(d*sqrt(d));
}

// Jendersie & d'Eon (2023), equations 3-7, evaluated for a 12 µm
// droplet. Limit the unresolved peak. The disc itself is in space().
float dropletPhase(float mu) {
    const float g = .4415533, a = 23.37752;
    float draine = phase(mu,g)*(1.+a*mu*mu)/(1.+a*(1.+2.*g*g)/3.);
    return min(48.,mix(phase(mu,.9904552),draine,.2827351));
}

// In a bank, many scattering events smear out the narrow horizon and
// the antisolar arc. Sample a broad sector of the sky above the parcel
// instead of projecting the horizon onto the inside of the cloud.
vec3 cloudTwilight(vec3 ray, float altitude) {
    vec3 sector = vec3(.61*ray.x, .146 + .067*ray.y, .61*ray.z);
    return twilightAirAt(sector, frame.sun.y, altitude);
}

// The upper discharge and its path to the cloud base light condensate
// in 3D. Integrating this source with the same extinction as daylight
// lets a foreground bank hide an illuminated tower behind it.
vec3 lightningSource(vec3 point, float density) {
    if (frame.lightning.w <= .0001)
        return vec3(0.);
    vec3 top = frame.lightning.xyz;
    vec3 base = frame.flashCenters[3].xyz;
    vec3 stem = top - base;
    float along = clamp(dot(point-base,stem) / max(1.,dot(stem,stem)),0.,1.);
    float distanceM = length(point - mix(base,top,along));
    float core = exp(-distanceM * .0021);
    float diffuse = exp(-.00082 * length(point-top));
    float energy = (.89*core + .19*diffuse) * (.94 - .43*density);
    return vec3(.69,.75,1.) * (energy*frame.lightning.w);
}

// Reuse the column at the shaded point over the first few hundred
// metres. Include its local erosion near the interface and broaden
// the shadow filter with distance along the light cone.
float parcelProbe(CloudField field, Parcel p, float h, vec3 stepM, float distanceM) {
    float cover = 1. - .86 * field.sheet * (1. - field.convection);
    vec3 stroke = stepM - field.eastUpSouth[1] * (dot(stepM,field.eastUpSouth[1]) * field.stretch);
    vec4 thermal = vapor(p.core + stroke * (12./131072.));
    float shape = p.body + plume(thermal) - cloudProfile(h, p.cap, p.floorOffset, field.sheet, p.tower);
    shape = cloudHead(h,p.tower,shape);
    float ice = smoothstep(.138,.22,p.tower.x) * smoothstep(.64,.832,h+p.tower.y);
    vec4 ripple = vapor(p.flank + stepM.zxy * (1./4096.));
    shape += mantle(ripple,h,shape,cover)*(1.-.27*field.convection-.54*ice) + p.erosion * exp(-distanceM*.018);
    return condensed(shape,h,field.convection,min(.068,.004 + distanceM*.000118));
}

// Optical thickness along the beam, and visibility of the diffuse sky.
// Beyond the near probes the ray can enter an entirely different tower,
// even when the local parcel has a low ceiling.
vec2 cloudOcclusion(CloudField field, Parcel p, float h, vec3 delta, vec3 sun, bool fast, float inverseDepth) {
    float rise = beamDirection().y * inverseDepth;
    float reach = min(8100., (rise >= 0. ? 1.-h : h) / max(.000001,abs(rise)));
    float depth = 0.;
    float start = 0.;
    for (int i=0; i<(fast ? 4 : 8); ++i) {
        float end = min(reach, (exp2((fast ? 2.15 : 1.15) * float(i+1)) - 1.) * 14.);
        float d = mix(start, end, .46);
        float level = h + d*rise;
        float density;
        if (fast || i < 4) {
            density = parcelProbe(field,p,level,sun*d,d);
        } else {
            density = cloudSample(field,delta + sun*d,level,vec3(0.),min(.082,.000087*d),0.).density;
        }
        depth += (end - start) * density;
        start = end;
        if (end >= reach || depth > 2750.)
            break;
    }
    float openSky = 1. - smoothstep(.31,.79,p.shade);
    if (!fast) {
        vec3 up = field.eastUpSouth[1];
        float above = parcelProbe(field,p,h+156.*inverseDepth,up*156.,156.);
        float high = parcelProbe(field,p,h+663.*inverseDepth,up*663.,663.);
        openSky = mix(openSky,1.-(.57*above+.43*high),.72);
        // Tall banks intercept much of the diffuse sky even when
        // a nearby cavity admits the direct solar beam.
        float upper = h + 1760.*inverseDepth;
        if (field.convection > .0 && upper < 1.) {
            float ceiling = cloudSample(field,delta+up*1760.,upper,vec3(0.),.104,0.).density;
            openSky *= 1. - .53*ceiling*field.convection;
        }
    }
    return vec2(.016 * depth, openSky);
}

// The sun can be below the horizon at cloud base and above it at the
// anvil. At grazing angles evaluate the beam at the scattering point,
// including the change in local vertical over a long sight line.
vec3 cloudBeam(vec3 beam, float altitude, float t, float mu, float y) {
    float elevation = beamDirection().y;
    if (elevation >= .28)
        return beam;
    float solar = elevation + t*frame.world.y*(mu-y*elevation);
    vec3 light = beamLightAt(altitude*.001,solar);
    return mix(light,beam,smoothstep(.17,.28,elevation));
}
#endif
