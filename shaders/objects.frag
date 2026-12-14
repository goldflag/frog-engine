#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "light.glsl"
#include "bay_water.glsl"
#include "city_light.glsl"
layout(location = 0) in vec3 origin;
layout(location = 1) flat in vec3 normal;
layout(location = 2) in vec3 uv;
layout(location = 3) flat in uvec3 style;
layout(location = 0) out vec4 color;

float box(vec2 p, vec2 extent, vec2 aa) {
    vec2 mask = 1. - smoothstep(extent - aa, extent + aa, abs(p));
    return mask.x * mask.y;
}
float band(float p, float radius, float aa) {
    return 1. - smoothstep(radius - aa, radius + aa, abs(p));
}
vec3 decodeColor(uint rgb) {
    vec3 s = vec3((rgb >> 16) & 255u, (rgb >> 8) & 255u, rgb & 255u) / 255.;
    return s * (s * (s * .305306011 + .682171111) + .012522878);
}
layout(set = 0, binding = 25) uniform texture2D skyline;
uint silhouette(vec2 coordinate) {
    vec2 q = (coordinate - vec2(2700., 400.)) * (2. / 3.) + 2048.;
    if (min(q.x, q.y) < 0. || max(q.x, q.y) >= 4096.)
        return 0u;
    return uint(texelFetch(sampler2D(skyline, bayLinear), ivec2(q), 0).r * 65535. + .5);
}
// A view-independent 1.5 m skyline field also includes what is behind the
// eye. Ray marching is confined to nearby panes, with analytic sky above.
vec3 reflection(vec3 r, vec3 n, float solar, float range, float texel) {
    vec3 sky = skyAt(solar);
    float day = smoothstep(-.15, .25, solar);
    float low = smoothstep(-.18, .22, r.y);
    vec3 concrete = mix(vec3(.001, .002, .004), vec3(.041, .043, .047), day);
    vec3 c = mix(concrete, sky * vec3(.65, .78, .97), low);
    c += sky * .55 * exp(-abs(r.y) * 6.);
    float strength = 1. - smoothstep(240., 1150., range);
    if (strength <= 0. || r.y > .95 || abs(n.y) > .55)
        return c;
    vec3 start = origin + n * 1.6;
    float t = 2., last = 0.;
    for (int i = 0; i < 13; i++) {
        vec3 p = start + r * t;
        if (p.y < 0. || p.y > 339.)
            break;
        uint s = silhouette(p.xz);
        float height = .5 * float(s >> 6);
        if (height >= p.y && s != 0u) {
            for (int j = 0; j < 3; j++) {
                float mid = (last + t) * .5;
                vec3 pt = start + r * mid;
                uint probe = silhouette(pt.xz);
                if (.5 * float(probe >> 6) > pt.y) {
                    t = mid;
                    s = probe;
                } else
                    last = mid;
            }
            p = start + r * t;
            float signature = float(s & 63u);
            float floorY = p.y * (.232 + .048 * fract(.73 * signature));
            float windowX = (p.x + p.z) * .31;
            float detail = 1. - smoothstep(.09, .65, texel + t * .002);
            float pane = step(.24, fract(floorY)) * step(.21, fract(windowX));
            float tint = fract(signature * .613);
            float variation = hash12(floor(vec2(windowX, floorY)));
            float shade = mix(.65, 1. - pane * (.63 - .28 * variation), detail);
            vec3 body = mix(vec3(.055, .077, .093), vec3(.352, .312, .278), tint);
            float ambient = .28 + .72 * smoothstep(0., height, p.y);
            vec3 reflectance = body * (sky * 1.56 + vec3(day * .40)) * ambient * shade;
            reflectance += vec3(.295, .2, .109) * (1. - day) * detail * pane * step(.64, variation);
            return mix(c, reflectance, strength * (1. - smoothstep(170., 420., t)));
        }
        last = t;
        t = t * 1.37 + 3.6;
    }
    return c;
}

// An inset room follows the view through a pane. Intersect the first side,
// floor, ceiling or back wall without adding geometry to the building mesh.
vec3 room(vec2 aperture, vec3 ray, vec3 n, float seed, float texel) {
    vec3 tangent = vec3(-n.z, 0., n.x);
    vec3 dir = vec3(dot(tangent, ray) * .50, ray.y * .32, max(.01, -dot(n, ray)) * .23);
    vec2 towards = mix(aperture, 1. - aperture, step(vec2(0.), dir.xy));
    vec3 time = vec3(towards, 1.) / max(abs(dir), vec3(.0001));
    float t = min(time.z, min(time.x, time.y));
    vec3 p = vec3(aperture, .0) + dir * t;
    float ceiling = step(.996, p.y), flooring = 1. - step(.006, p.y);
    float divider = box(vec2(p.x - .30 - seed * .38, p.y - .32), vec2(.18, .24), vec2(.018 + texel * .13));
    float val = .40 + .32 * ceiling - .21 * flooring - .13 * step(.999, p.z) - .16 * divider;
    float strip = box(vec2(p.x - .5, fract(p.z * 3.) - .5), vec2(.31, .082), vec2(.018 + texel * .15));
    vec3 tint = mix(vec3(.70, .80, .87), vec3(1., .84, .65), seed);
    return tint * val + vec3(.82, .87, .92) * ceiling * strip;
}
void main() {
    vec3 delta = relativePoint(origin);
    float dist = length(delta);
    vec3 ray = delta / max(dist, .001);
    vec3 n = normalize(normal);
    vec3 sun = frame.sun.xyz;
    float solar = sun.y;
    float direct = max(0., dot(n, sun));
    float lit = direct > .001 ? visibility(origin, n) : 0.;
    float night = 1. - smoothstep(-.08, .085, solar);
    vec3 sunColor = sunlight(origin.y * .001);
    vec3 sky = skylight() * vec3(1.55, 1.29, 1.05);
    float facing = max(.015, abs(dot(ray, n)));
    float scale = 2. * frame.upTan.w * dist / frame.viewport.y;
    float texel = scale / max(.18, facing);
    uint kind = style.z, seed = style.y;
    float variation = float(seed & 255u) / 255.;
    vec3 paint = decodeColor(style.x);
    bool home = (style.x & 0x01000000u) != 0u;
    bool industrial = (style.x & 0x02000000u) != 0u;
    bool curtain = (style.x & 0x04000000u) != 0u;
    float ao = .67 + .27 * n.y;
    float specular = 0.;
    vec3 emission = vec3(0.);
    float glass = 0.;
    float gloss = 0.;
    float windowTint = 1.;
    vec2 glassRipple = vec2(0.);
    vec3 inside = vec3(0.);
    vec2 st = uv.xy;
    if (kind == 7u) {
        vec3 sea = bayOcean(origin.xz, ray, dist, texel, lit);
        vec3 foam = vec3(.67, .79, .81) * (sky + sunColor * lit * direct);
        vec3 wake = mix(sea, foam, foamCoverage(st, origin.xz));
        color = displayColor(aerialPerspective(wake, ray, dist * .001, .0));
        return;
    }
    if (kind == 10u || kind == 4u) {
        bool custom = kind == 4u;
        float rise = home ? 3.05 : (industrial ? 5.3 : 3.73);
        if (!custom)
            rise = uv.z / max(1., floor(uv.z / rise + .5));
        float width = curtain ? 1.55 : (home ? 2.48 : 2.15) + variation * .78;
        vec2 unit = vec2(width, max(rise, 1.9));
        vec2 coord = st / unit;
        vec2 cell = floor(coord);
        vec2 q = fract(coord) - .5;
        vec2 aa = clamp(.64 * texel / unit, vec2(.008), vec2(.46));
        bool first = cell.y == 0.;
        bool storefront = first && !home && !industrial;
        vec2 opening = curtain ? vec2(.472, .40) : home ? vec2(.275, .282) : vec2(.325, .311);
        if (storefront)
            opening = vec2(.435, .404);
        if (industrial)
            opening = vec2(.32, .135);
        if ((seed & 2048u) > 0u && !home && !industrial)
            opening.x = .457;
        q.y -= industrial ? .24 : .04;
        float frameMask = box(q, opening + .044, aa);
        float pane = box(q, opening, aa);
        float farAmount = smoothstep(.35, 1.8, texel);
        float show = st.y < 0. ? 0. : 1.;
        pane *= show;
        frameMask *= show;
        float inner = band(q.x, .010, aa.x) + band(q.y - .117, .009, aa.y);
        float trim = band(q.y + .49, .024, aa.y);
        float window = hash12(cell + vec2(float(seed % 1024u), float((seed >> 10) % 1024u)));
        windowTint = mix(.68 + .52 * window, .94, farAmount);
        // Small deviations at panel edges and floor-to-floor tint changes.
        float floorBand = hash12(vec2(cell.y, float(seed % 1071u)));
        glassRipple = (q * q * q * .052 + vec2(window - .5, floorBand - .5) * .009) * (1. - farAmount);
        windowTint *= mix(.74, 1., smoothstep(.09, .21, floorBand));
        float blind = band(q.y - .28, .045 + .19 * variation, aa.y);
        windowTint += blind * .42 * step(.76, window) * (1. - farAmount);
        float lip = box(q + vec2(.0, .035), opening + vec2(.053, .042), aa);
        float border = clamp(lip - pane, 0., 1.) * (1. - farAmount);
        vec3 wall = paint;
        if (!home && !industrial && !curtain) {
            float stripe = band(fract(coord.x * .33333) - .5, .028, aa.x * .5);
            wall *= .90 + .1 * floorBand - .18 * stripe;
        }
        if (home) {
            // Painted siding and shallow window recesses.
            float wood = band(fract(st.y * 4.) - .5, .12, max(.025, texel * 2.));
            wall *= 1. - .18 * wood * (1. - smoothstep(.03, .22, texel));
        }
        wall *= 1. - .18 * trim * (1. - farAmount);
        wall *= 1. - .49 * border;
        float masonry = step(.61, variation) * float(!curtain && !home);
        if (masonry > .0 && texel < .48) {
            vec2 brick = st * vec2(3.71, 10.);
            brick.x += fract(floor(brick.y) * .5);
            float joints = box(fract(brick) - .5, vec2(.472, .445), clamp(texel * vec2(2., 5.), .01, .44));
            wall *= mix(.70, 1.03, joints);
        }
        wall =
            mix(wall, curtain ? vec3(.078, .103, .118) : paint * 1.27, (frameMask - pane) * (1. - farAmount));
        wall = mix(wall, vec3(.119, .121, .125), band(st.y - .11, .22, texel));
        if (!custom) {
            float crown = uv.z - st.y;
            wall *= 1. - .23 * band(crown - .29, .09, texel);
            wall = mix(wall, paint * 1.14, band(crown, .13, texel));
            if (crown < .23)
                pane = 0.;
        }
        paint = wall;
        glass = mix(pane * (1. - .79 * clamp(inner, 0., 1.) * (1. - farAmount)),
                    4. * opening.x * opening.y * show, farAmount);
        gloss = glass;
        if (texel < .30 && glass > .05 && !industrial) {
            vec3 interiorColor = room(clamp(.5 + .5 * q / opening, 0., 1.), ray, n, window, texel);
            inside = interiorColor * (1. - smoothstep(.095, .30, texel)) * .16;
        }
        if (night > 0.) {
            emission =
                night * interior(cell, seed, home, curtain, storefront, glass, smoothstep(.75, 3.8, texel));
            float spill = exp(-.14 * max(st.y, 0.));
            emission += night * paint * vec3(.067, .038, .016) * spill;
        }
        ao *= mix(.48, 1., smoothstep(.2, home ? 3.8 : 8., st.y));
    } else if (kind == 11u || kind == 12u) {
        // A flat membrane, gravel, asphalt shingles or terracotta. Keep the
        // layer in the footprint's own axes, independent of the camera.
        float v = float((seed >> 12) & 255u) / 255.;
        paint = mix(vec3(.105, .098, .09), vec3(.49, .478, .443), v);
        if (home)
            paint *= .57;
        if (!home && !industrial)
            paint *= .72;
        float speckle = lattice(origin.xz * .28).x;
        paint *= .91 + .23 * speckle;
        float streak = lattice(st * vec2(.47, .054)).x;
        paint += streak * .039;
        if (kind == 12u)
            paint = mix(vec3(.093, .086, .076), vec3(.32, .119, .057), v * v);
        if (industrial)
            paint += .16;
        if (texel < 1.2) {
            float seam = band(fract(st.x * .53) - .5, .012, max(.012, .34 * texel));
            paint *= 1. + (.14 * lattice(st * .86).x - .105 * seam) * (1. - smoothstep(.15, 1.2, texel));
            if (kind == 12u)
                paint *= 1. - .2 * band(fract(st.y * 3.) - .5, .12, max(.01, 1.35 * texel)) *
                                  (1. - smoothstep(.055, .22, texel));
        }
        specular = .022;
    } else if (kind == 14u || kind == 15u) {
        paint = mix(vec3(.134, .143, .14), vec3(.44, .446, .40), variation);
        if (n.y > .7) {
            float rim = max(abs(st.x), abs(st.y));
            if (kind == 15u) {
                float radial = length(st);
                float fan = band(radial, .72, .035);
                float holes = .54 + .46 * sin(st.x * 36.) * sin(st.y * 36.);
                paint *= 1. - fan * (.66 + .20 * holes);
                paint += band(radial - .729, .033, .02) * .079;
            } else
                paint *= 1. - .39 * band(rim - .92, .031, .013);
        } else {
            float vent = band(fract(uv.z * 14.) - .5, .23, .07);
            paint *= .77 - .33 * vent;
        }
        specular = .084;
    } else if (kind == 8u || kind == 9u) {
        // Occupied offices still reflect the surroundings in daylight.
        float panel = fract(floor(st.x) * .618034);
        vec2 aperture = vec2(fract(st.x), st.y);
        vec2 q = aperture - .5;
        float detail = 1. - smoothstep(.16, .68, texel);
        float roller = step(.68, panel) * smoothstep(.88 - .56 * panel, .94 - .56 * panel, st.y) * detail;
        glass = .96;
        gloss = .89;
        glassRipple = (q * q * q * .043 + vec2(panel - .5, .5 - panel) * .008) * detail;
        windowTint = .82 + .22 * panel;
        if (detail > 0.) {
            vec3 roomColor = room(aperture, ray, n, panel, texel);
            inside = mix(roomColor, vec3(.74, .77, .73), roller) * detail * .29;
        }
        if (kind == 9u) {
            emission = paint * night * (.52 + .68 * panel) * (1. - .62 * roller);
            paint = vec3(.078, .143, .18);
        }
    } else if (kind == 1u) {
        glass = .90;
        gloss = 1.;
        windowTint = .88;
    } else if (kind == 2u) {
        specular = .12;
    } else if (kind == 3u) {
        paint *= 1. + .1 * lattice(st * 1.8).x;
    } else if (kind == 5u || kind == 6u) {
        emission = (kind == 6u ? vec3(1.7, .016, .008) : paint * 1.8) * (.07 + night);
    }
    if (night > 0.)
        emission += night * floodLight(origin, n, paint, kind);
    vec3 ambient = sky * ao + vec3(.032, .027, .020) * smoothstep(-.08, .35, solar);
    vec3 light = ambient + sunColor * (direct * lit);
    vec3 base = paint * light;
    vec3 r = reflect(ray, n);
    if (glass > 0.) {
        vec3 tangent = vec3(-n.z, 0., n.x);
        vec3 shiny = normalize(r + tangent * glassRipple.x + vec3(0., glassRipple.y, 0.));
        vec3 refl =
            reflection(shiny, n, solar, dist, scale) * windowTint * (.53 + .44 * pow(1. - facing, 3.));
        vec3 tint = kind == 1u ? paint : vec3(.038, .066, .083);
        vec3 pane = refl * (.83 + .17 * lit) + tint * light * (kind == 1u ? .55 : .47);
        pane += inside * facing * (ambient + .075 * sunColor);
        base = mix(base, pane, glass);
    }
    float glint = max(.0, dot(r, sun));
    base += sunColor * lit * (specular * pow(glint, 68.) + gloss * pow(glint, 360.) * .95);
    color = displayColor(aerialPerspective(base + emission, ray, dist * .001, origin.y * .001));
}
