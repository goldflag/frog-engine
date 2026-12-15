#ifndef FROG_CLOUD_TRANSPORT
#define FROG_CLOUD_TRANSPORT
#include "cloud_light.glsl"

// A separate sequence for each cloud bank. Stratify the entire set
// of samples for a frozen camera and use a rotating phase in motion.
// Scrambling the phase per pixel avoids diagonal bands on a bright rim.
float cloudStep(ivec2 pixel, uint seed) {
    uvec2 p = uvec2(pixel);
    uint h = (p.x*73856093u ^ p.y*19349663u) + seed;
    h = (h ^ (h >> 13)) * 2246822519u;
    h ^= h >> 16;
    float stepSize = frame.metering.z > 0. ? 1./frame.metering.z : .381966;
    return fract(float(h & 65535u)/65536. + frame.sampleInfo.w*stepSize);
}

void integrateDeck(ivec2 px, vec3 ray, float eyeHeight, bool fast, out vec4 radiance, out vec4 distances) {
    radiance = distances = vec4(0.);
    vec2 limits=cloudLimits();
    float base = frame.weather.y, layer = frame.weather.z;
    vec2 chord = layerChordAt(eyeHeight, ray.y, cloudRange(), limits);
    if (chord.y <= chord.x || layer < 1.)
        return;
    CloudField field = cloudField();
    vec3 axis = field.eastUpSouth * ray;
    vec3 sun = field.eastUpSouth * beamDirection();
    vec3 origin = field.eastUpSouth[1] * eyeHeight;
    float sheet = field.sheet;
    float storm = weatherRain();
    float mu = clamp(dot(ray,beamDirection()), -1., 1.);
    // The first scattering has a strong forward lobe. The second and
    // higher orders retain less angular information and reach further.
    float single = .25 * dropletPhase(mu);
    float forward = .177 * phase(mu,.585) + .103 * phase(mu,-.34);
    float broad = .17 * phase(mu,.235) + .099 * phase(mu,-.22);
    vec3 direct = beamLight((base + .44 * layer) * .001);
    // Indirect light takes on the sky colour. In low, grazing sunlight
    // the droplet phase function couples all three wavelengths, with
    // several bounces before escape from an optically thick column.
    float lowSun = 1. - smoothstep(-.025, .265, beamDirection().y);
    vec3 ambient = skyAt(frame.sun.y) * vec3(1.36, 1.18, 1.) +
                   .142 * cloudTwilight(ray,base + .41*layer) + .037 * direct;
    // A deep tower intercepts diffuse light from sunlit condensate
    // all around it. At high sun that source is much less blue than
    // clear-sky fill, even when the nearest illuminated lobe is hidden.
    float deep = field.convection;
    float vault = smoothstep(.025,.39,beamDirection().y) * deep;
    vec3 diffuse = mix(ambient, vec3(dot(ambient,vec3(.29,.61,.10))), .56 * vault);
    float ground = smoothstep(-.04, .33, beamDirection().y) * (1.-.85*sheet);
    // Forward transmission through a dry stratiform bank also feeds
    // a weakly directional, multiply scattered source near its base.
    float stratus = sheet * (1.-storm) * (1.-smoothstep(2400.,4600.,layer));
    stratus *= smoothstep(-.04,.22,beamDirection().y);
    vec3 transmitted = .53 * ambient + .023 * direct;
    transmitted *= vec3(.89,1.03,1.26);
    vec3 accum = vec3(0.);
    float underlight = 0.;
    float trans = 1.;
    float mean = 0., front = 0., back = 0.;
    float nearest = max(0., max(limits.x - eyeHeight, eyeHeight - limits.y));
    // At altitude the first intersection can lie many kilometres away.
    // Limit growth until the far field so a step cannot skip the lit rim.
    float above = smoothstep(4000.,21500.,nearest);
    float slant = max(0.,chord.x-nearest);
    float bias = slant/(1.+slant*.000083);
    nearest = mix(nearest,chord.x-bias,above);
    float spacing = 16. + 67.*smoothstep(13600.,72400.,nearest);
    WeatherMarch march = startMarch(chord, nearest, fast ? 104. : spacing, fast ? .106 : .018);
    float jitter = fast ? 0. : cloudStep(px,0u) - .5;
    // At speed, parallax breaks up the ray steps on its own.
    float motion = smoothstep(4.,40.,length(frame.cloudHistory.xyz));
    float curve = (1. - ray.y * ray.y) * (.5 * frame.world.y);
    float pixelAngle = 4. * frame.upTan.w / frame.viewport.y;
    for (int i=0; i<(fast ? 50 : 280); ++i) {
        vec2 interval = nextInterval(march, chord);
        float width = max(0., interval.y - interval.x);
        float blur = smoothstep(104., 1050., width);
        float t = interval.x + (.5 + jitter * (.69 + .31 * blur) * (1. - .36 * motion)) * width;
        vec3 delta = origin + axis * t;
        float altitude = eyeHeight + t*(ray.y + t*curve);
        vec3 profile = cloudColumn(ray.xz*t,altitude);
        float h=profile.x;
        if(h<=0.) {
            if (interval.y >= chord.y) break;
            continue;
        }
        vec3 detail = fast ? vec3(0.) : erosionBands(max(pixelAngle*t, .054*width));
        float soft = .001 + .043 * blur;
        Parcel parcel = cloudSample(field, delta, h, detail, soft, profile.y);
        float rho = parcel.density;
        if (rho > .0005) {
            vec2 access = beamDirection().y > -.09 ?
                cloudOcclusion(field,parcel,h,delta,sun,fast,profile.z) : vec2(45.,.25);
            vec3 incident = cloudBeam(direct,altitude,t,mu,ray.y);
            float tau = access.x * (1. + .24*deep);
            float vertical = smoothstep(.06,.78,h);
            float fill = .12 + .108*vertical + .373*access.y;
            fill *= 1. - deep*(.29-.18*vertical);
            fill *= 1. - storm * (.60 - .44*vertical);
            // The first angular moment of the diffuse field survives in
            // dense cloud. Looking up is brighter than looking down, with
            // a weaker bias towards the source even far from a sunlit edge.
            float interior = (1.-access.y) * smoothstep(2.,25.,tau);
            fill *= 1. + interior * (.36*ray.y + .16*mu);
            // Successive scattering orders have wider lobes, a longer
            // mean free path and progressively less directional contrast.
            float rim = single*exp(-tau) + forward*exp(-.60*tau);
            float core = broad*exp(-.31*tau) + .201*exp(-.112*tau) + .112*exp(-.044*tau);
            float powder = 1. - .63*exp(-rho * 7.);
            float scatter = (rim + core*powder) * (.50 + .50*vertical) * (.68 + .32*access.y);
            scatter *= 1. - .28*lowSun*(1.-smoothstep(.83,.99,mu));
            scatter *= 1. - vault * (.28-.167*access.y);
            vec3 bounce = incident * (ground * (.016 + .004*deep) * (.53+.47*access.y));
            float alpha = 1. - exp(-rho * min(460.,width) * .016);
            float weight = alpha * trans;
            vec3 lower = transmitted * (stratus * (1.-vertical) * (.64+.59*access.y));
            vec3 flash = lightningSource(ray*t+vec3(0.,eyeHeight,0.),rho);
            accum += (diffuse * fill + incident * scatter + bounce + lower + flash) * weight;
            // Accumulate the response to light from the ground. Sample
            // the neighbourhood just once, at the resulting mean depth.
            underlight += weight * (.17+.74*access.y+.26*(1.-rho)) * (1.-.59*vertical);
            mean += t * weight;
            if (trans > .98)
                front = interval.x;
            if (trans > .12)
                back = interval.y;
            trans -= weight;
            if (trans < .012)
                break;
        }
        if (interval.y >= chord.y)
            break;
    }
    if (trans > .99998)
        return;
    mean /= 1. - trans;
    vec3 color = accum / (1. - trans);
    color += cloudGlow(ray,mean,eyeHeight+mean*(ray.y+curve*mean),base) * (underlight/(1.-trans));
    float mid = max(0., eyeHeight * .001 + .0005 * mean * (ray.y + .5 * curve * mean));
    float deltaH = abs(.000289 * mean * (ray.y + curve * mean));
    vec2 column = (.0005 * mean) * (exp(-max(0.,mid-deltaH) * invScale) +
                                    exp(-(mid+deltaH) * invScale));
    // Above the troposphere the density is concentrated near the far
    // endpoint. Use the exponential column along the local zenith there.
    float high = smoothstep(15600.,41000.,eyeHeight);
    float solar = frame.sun.y;
    if (high > 0.) {
        vec3 normal = normalize(vec3(0.,1.+eyeHeight*frame.world.y,0.) + ray*(mean*frame.world.y));
        float cosine = max(.052,-dot(ray,normal));
        float top = max(.0,eyeHeight + mean*(ray.y+curve*mean)) * .001;
        vec2 end = (exp(-top*invScale)-exp(-eyeHeight*.001*invScale)) / (cosine*invScale);
        column = mix(column,max(end,vec2(0.)),high);
        mid = mix(mid,top+3.,high);
        solar = mix(solar,dot(frame.sun.xyz,normal),high);
    }
    vec3 aerial = airAt(color, ray, column, mid, solar);
    float opacity = (1. - trans) * cloudReach(mean);
    radiance = vec4(aerial * opacity, opacity);
    distances = vec4(min(front,mean), mean, max(back,mean), 0.) * (.001 * opacity);
}

#include "low_cloud_light.glsl"

void integrate(ivec2 px, vec3 ray, float eyeHeight, bool fast, out vec4 radiance, out vec4 distances) {
    if (clearAboveFog() >= 1.) {
        radiance = distances = vec4(0.);
        return;
    }
    integrateDeck(px,ray,eyeHeight,fast,radiance,distances);
    if (!hasScud() || (eyeHeight >= frame.weather.y && radiance.a > .992))
        return;
    vec4 low,lowDepths;
    integrateLow(px,ray,eyeHeight,fast,low,lowDepths);
    if (low.a < .0001)
        return;
    if (radiance.a < .0001) {
        radiance=low;
        distances=lowDepths;
        return;
    }
    bool below = lowDepths.y * radiance.a < distances.y * low.a;
    vec4 nearColor = below ? low : radiance, farColor = below ? radiance : low;
    vec4 nearDepth = below ? lowDepths : distances, farDepth = below ? distances : lowDepths;
    radiance = nearColor + farColor * (1.-nearColor.a);
    distances = nearDepth + farDepth * (1.-nearColor.a);
    // The two separate banks may have considerable clear air between
    // them. Keep the interval occupied by whichever one dominates.
    float first = nearColor.a / radiance.a;
    distances.x = mix(distances.x, nearDepth.x / first, smoothstep(.02,.29,first));
    distances.z = mix(distances.z, farDepth.z * radiance.a / farColor.a,
                      1.-smoothstep(.60,.95,first));
}
#endif
