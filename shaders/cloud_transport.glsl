#ifndef FROG_CLOUD_TRANSPORT
#define FROG_CLOUD_TRANSPORT
#include "cloud_scud.glsl"

float phase(float mu, float g) {
    float denom = max(.01, 1. + g * (g - 2. * mu));
    return (1. - g * g) / (denom * sqrt(denom));
}
// Integrate toward the sun in geometrically expanding intervals. Remove
// fine erosion as the cone widens. The envelope extends to the actual deck
// top, so elevated cloud towers can shade a low sunlit bank.
float opticalDepth(Parcel p, float h, vec3 sun, vec3 transported, float sheet, bool fast, float inverseDepth) {
    float deep = smoothstep(3800., 7750., frame.weather.z);
    float churn = .56 + .36 * (1. - .86 * sheet * (1. - deep));
    float rise = max(.05, beamDirection().y) * inverseDepth;
    float reach = clamp((1. - h) / rise, 0., 4400.);
    float depth = 0.;
    float start = 0.;
    for (int i=0; i<(fast ? 4 : 7); ++i) {
        float end = min(reach, (exp2((fast ? 2.10 : 1.20) * float(i+1)) - 1.) * 13.5);
        float distanceM = mix(start, end, .46);
        float altitude = h + distanceM * rise;
        vec4 core = vapor(p.core + sun * (distanceM * (12. / 131072.)));
        float shape = p.body + plume(core) - cloudProfile(altitude, p.cap, p.floorOffset, sheet, p.tower);
        if (i < (fast ? 2 : 4)) {
            vec4 detail = vapor(p.flank + transported.zxy * (distanceM / 4096.));
            shape += churn * mantle(detail, deep * smoothstep(.14,.42,altitude)) + p.erosion * max(.0, 1. - .017 * distanceM);
        }
        float spread = min(.055, distanceM * .000103);
        float density = smoothstep(.017+.014*deep-spread, .094-.02*deep+spread, shape);
        depth += (end - start) * density;
        start = end;
        if (end >= reach || depth > 1930.)
            break;
    }
    return .016 * depth;
}

void integrateDeck(ivec2 px, vec3 ray, float eyeHeight, bool fast, out vec4 radiance, out vec4 distances) {
    radiance = distances = vec4(0.);
    vec2 limits=cloudLimits();
    float base = frame.weather.y, layer = frame.weather.z;
    vec2 chord = layerChordAt(eyeHeight, ray.y, cloudRange, limits);
    if (chord.y <= chord.x || layer < 1.)
        return;
    CloudField field = cloudField();
    vec3 axis = field.eastUpSouth * ray;
    vec3 sun = field.eastUpSouth * beamDirection();
    vec3 origin = field.eastUpSouth[1] * eyeHeight;
    float sheet = field.sheet;
    float storm = weatherRain();
    vec3 stretched = sun - field.eastUpSouth[1] * (beamDirection().y * field.stretch);
    float mu = clamp(dot(ray,beamDirection()), -1., 1.);
    // The first scattering has a strong forward lobe. The second and
    // higher orders retain less angular information and reach further.
    float single = .71 * phase(mu, .74) + .29 * phase(mu, -.27);
    float broad = .66 * phase(mu, .29) + .34;
    vec3 direct = beamLight((base + .44 * layer) * .001);
    // Indirect light takes on the sky colour. In low, grazing sunlight
    // the droplet phase function couples all three wavelengths, with
    // several bounces before escape from an optically thick column.
    float lowSun = 1. - smoothstep(-.025, .265, beamDirection().y);
    float insolation = dot(direct, vec3(.285, .648, .067));
    direct = mix(direct, vec3(1.19,1.02,.86) * insolation, .30 * lowSun);
    vec3 ambient = skyAt(frame.sun.y) * vec3(1.36, 1.18, 1.) +
                   .109 * twilightAirAt(ray, frame.sun.y, eyeHeight) + .037 * direct;
    // A deep tower intercepts diffuse light from sunlit condensate
    // all around it. At high sun that source is much less blue than
    // clear-sky fill, even when the nearest illuminated lobe is hidden.
    float deep = field.convection;
    float vault = smoothstep(.025,.39,beamDirection().y) * deep;
    vec3 diffuse = mix(ambient, vec3(dot(ambient,vec3(.29,.61,.10))), .56 * vault);
    vec3 bounced = direct * (.116 * deep + .033 * (1.-sheet)) * smoothstep(-.04,.27,beamDirection().y);
    if (frame.sun.y < .01 && base < 7000.) {
        float night=1.-smoothstep(-.15,.01,frame.sun.y);
        float path=clamp((base+layer*.12-eyeHeight)/max(.1,ray.y),0.,22000.);
        float glow=night*urbanEmission(ray,path,.78)*exp(-base*.00029);
        diffuse += vec3(.069,.049,.046)*glow;
    }
    // Forward transmission through a dry stratiform bank also feeds
    // a weakly directional, multiply scattered source near its base.
    float stratus = sheet * (1.-storm) * (1.-smoothstep(2400.,4600.,layer));
    stratus *= smoothstep(-.04,.22,beamDirection().y);
    vec3 transmitted = .53 * ambient + .023 * direct;
    transmitted *= vec3(.89,1.03,1.26);
    vec3 accum = vec3(0.);
    float trans = 1.;
    float mean = 0., front = 0., back = 0.;
    float nearest = max(0., max(limits.x - eyeHeight, eyeHeight - limits.y));
    // At altitude the first intersection can lie many kilometres away.
    // Limit growth until the far field so a step cannot skip the lit rim.
    WeatherMarch march = startMarch(chord, nearest, fast ? 104. : 21., fast ? .106 : .027);
    float jitter = fract(52.982 * fract(dot(vec2(px), vec2(.06711056, .00583715))) +
                         frame.sampleInfo.w * .381966);
    jitter = fast ? 0. : jitter - .5;
    float curve = (1. - ray.y * ray.y) * (.5 * frame.world.y);
    for (int i=0; i<(fast ? 50 : 194); ++i) {
        vec2 interval = nextInterval(march, chord);
        float width = max(0., interval.y - interval.x);
        float blur = smoothstep(104., 1050., width);
        float t = interval.x + (.5 + jitter * (.69 + .31 * blur)) * width;
        vec3 delta = origin + axis * t;
        vec3 profile=cloudColumn(ray.xz*t,eyeHeight+t*(ray.y+t*curve));
        float h=profile.x;
        if(h<=0.) {
            if (interval.y >= chord.y) break;
            continue;
        }
        float detail = fast ? 0. : 1. - smoothstep(2150., 14800., t);
        float soft = .002 + .064 * blur;
        Parcel parcel = cloudSample(field, delta, h, detail, soft, profile.y);
        float rho = parcel.density;
        if (rho > .0005) {
            bool lit = beamDirection().y > -.09;
            float tau = lit ? opticalDepth(parcel,h,stretched,sun,sheet,fast,profile.z) : 45.;
            float alpha = 1. - exp(-rho * min(460.,width) * .016);
            float vertical = smoothstep(.06, .80, h);
            float interior = smoothstep(.31, .79, parcel.shade);
            float fill = .49 + .19 * vertical - .36 * interior;
            fill *= 1. - storm * (.58 - .34 * vertical);
            float transmission = .321 * single * exp(-tau) + .304 * broad * exp(-tau * .36) +
                                 .227 * exp(-tau * .086);
            float powder = .38 + .62 * (1. - exp(-rho * 8.4));
            float scatter = transmission * powder * (.57 + .43 * vertical) * (1. - .078 * deep);
            scatter *= 1. - .40 * lowSun * (1. - smoothstep(.83, .99, mu));
            float weight = alpha * trans;
            vec3 lower = transmitted * (stratus * (1.-vertical) * (1.15-.68*interior));
            // Higher scattering orders have a wide lobe and weaker
            // apparent extinction. The upper, exposed parts collect
            // more of this energy than the floor or rain shaft.
            float escape = (.08 + .92 * vertical) * exp(-.024 * tau) * (.72 + .28 * powder);
            accum += (diffuse * fill + direct * scatter + bounced * escape + lower) * weight;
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
    float mid = max(0., eyeHeight * .001 + .0005 * mean * (ray.y + .5 * curve * mean));
    float deltaH = abs(.000289 * mean * (ray.y + curve * mean));
    vec2 column = (.0005 * mean) * (exp(-max(0.,mid-deltaH) * invScale) +
                                    exp(-(mid+deltaH) * invScale));
    vec3 aerial = airAt(color, ray, column, mid, frame.sun.y);
    float opacity = (1. - trans) * (1. - smoothstep(56000., cloudRange, mean));
    radiance = vec4(aerial * opacity, opacity);
    distances = vec4(min(front,mean), mean, max(back,mean), 0.) * (.001 * opacity);
}

#include "low_cloud_light.glsl"

void integrate(ivec2 px, vec3 ray, float eyeHeight, bool fast, out vec4 radiance, out vec4 distances) {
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
