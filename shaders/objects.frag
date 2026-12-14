#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "local_light.glsl"
#include "light.glsl"
#include "materials.glsl"
#include "city_light.glsl"
#include "architecture.glsl"
#include "glazing.glsl"
#include "bay_street_names.glsl"
#include "display_board.glsl"
#include "masonry.glsl"
#include "lagoon.glsl"
#include "tilework.glsl"
#include "street_lights.glsl"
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
#include "building_roofs.glsl"
#include "building_walls.glsl"
#include "tower_facades.glsl"
vec3 reflection(vec3 r, vec3 n, float solar, float range, float texel) {
    uint kind = style.z & 255u;
    bool windscreen = kind == 25u || kind == 27u;
    bool vehicle = kind == 24u || kind == 25u || (kind >= 27u && kind <= 31u);
    float agl = kind == 10u ? uv.y : vehicle ? uv.z : origin.y;
    return reflectedGlazing(origin, r, n, solar, range, texel, agl, windscreen);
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
#include "timber.glsl"
#include "coachwork.glsl"
#include "landmark_panels.glsl"
#include "airside.glsl"
void main() {
    vec3 delta = relativePoint(origin);
    float dist = length(delta);
    vec3 ray = delta / max(dist, .001);
    bool sculpted = style.z == 0u && (style.x & 0x50000000u) == 0x50000000u;
    bool smoothSkin = style.z == 47u && (style.x >> 24u) == 0u;
    vec3 n = sculpted || smoothSkin ? normalize(uv) : coachworkNormal();
    if (style.z == 48u)
        n = cabinNormal(normal, uv);
    vec3 sun = beamDirection();
    float solar = frame.sun.y;
    float direct = max(0., dot(n, sun));
    float lit = direct > .001 ? visibility(origin, n) : 0.;
    vec2 terrainLight=reliefVisibility(delta.xz,origin.y);
    float night = 1. - smoothstep(-.08, .085, solar);
    vec3 sunColor = beamLight(origin.y * .001) * (sunTransmission(delta)*terrainLight.x);
    vec3 sky = surfaceSky(origin.y,delta.xz) * terrainLight.y * vec3(1.55, 1.29, 1.05);
    float facing = max(.015, abs(dot(ray, n)));
    float scale = 2. * frame.upTan.w * dist / frame.viewport.y;
    float texel = scale / max(.18, facing);
    uint kind = style.z & 255u, seed = style.y;
    uint code = (style.z >> 8u) & 4095u, detail = style.z >> 20u;
    uint finish = finishOf(code), city = districtOf(code);
    bool building = kind >= 10u && kind <= 15u;
    float rough = .79, f0 = .036;
    float variation = float(seed & 255u) / 255.;
    float character = float((seed >> 12) & 255u) / 255.;
    vec3 paint = decodeColor(style.x);
    if (kind == 24u || kind == 25u || (kind >= 27u && kind <= 31u)) {
        color = coachwork(ray, n, dist, lit, sunColor, sky, paint);
        return;
    }
    if (kind == 36u) {
        vec3 litSign = displayBoard(style.x, uv.xy, texel, night, sky + sunColor * (direct * lit));
        color = displayColor(aerialPerspective(litSign, ray, dist * .001, origin.y * .001, 1.));
        if (temporalScene)
            color.a = skipLocalLight;
        return;
    }
    if (kind == 37u) {
        vec3 reflected;
        vec3 pool = lagoonSurface(origin, ray, texel, paint, sunColor, sky, lit, reflected);
        if (style.x >> 24u == 1u)
            pool = reflectedTiers(pool, uv, reflected, texel, sky, sunColor * lit);
        color = displayColor(aerialPerspective(pool, ray, dist * .001, origin.y * .001, 1.));
        if (temporalScene)
            color.a = skipLocalLight;
        return;
    }
    if (kind == 32u && seed != 0u) {
        float ink = bayStreetName(seed - 1u, vec2(uv.x - .6225, .136 - uv.y), vec2(.567,.112), texel);
        paint = mix(paint, vec3(.010,.012,.014), ink);
    }
    if (building) paint = wallPigment(paint, finish);
    bool home = (style.x & 0x01000000u) != 0u;
    bool industrial = (style.x & 0x02000000u) != 0u;
    bool curtain = (style.x & 0x04000000u) != 0u;
    float ao = .67 + .27 * n.y;
    float specular = 0.;
    vec3 emission = vec3(0.);
    float glass = 0.;
    float gloss = 0.;
    float windowTint = 1.;
    float reflective=.45;
    vec3 glassColor=vec3(.038,.066,.083);
    vec2 glassRipple = vec2(0.);
    vec3 inside = vec3(0.);
    vec2 st = uv.xy;
    // Gold film on Asahi's curtain wall and the smooth gilded Flame.
    // Their reflected sky inherits the coating's wavelength dependence.
    bool gilt = (kind == 1u || sculpted) && (style.x & 0x08000000u) != 0u;
    if (kind >= 47u && kind <= 53u) {
        terminalFinish(kind, st, texel, n, ray, night, paint, glassColor, glass, inside, gloss,
                       specular, emission, reflective, ao);
    } else if (gilt) {
        glass = 1.;
        gloss = sculpted ? .94 : .67;
        reflective = sculpted ? .91 : .71;
        glassColor = paint * .58;
        float wash = .28 + .72 * max(.0, dot(n, vec3(-.65, .71, -.27)));
        emission = paint * night * (sculpted ? .14 * wash : .006);
    } else if (kind == 0u && (style.x & 0x40000000u) != 0u) {
        // Backlit stone or a monument illuminated by lamps at its feet.
        bool marble = (style.x & 0x20000000u) != 0u;
        float facingLight = .23 + .77 * max(0.,dot(n,vec3(.34,-.61,.71)));
        vec3 warm = vec3(1.,.84,.67);
        emission = night * paint * (marble ? vec3(.17,.085,.029) : warm*.23*facingLight);
        specular = .037;
    } else if (kind == 4u && (style.x & 0x80000000u) != 0u) {
        LandmarkSkin skin = landmarkSkin(st, ray, n, dist, texel, night, rough, direct);
        paint = skin.wall;
        glassColor = skin.tint;
        inside = skin.interior;
        emission = skin.glow;
        glass = skin.pane;
        reflective = skin.reflectance;
        windowTint = skin.attenuation;
        ao *= skin.skyView;
        glassRipple = skin.ripple;
        building = true;
    } else if (kind == 10u || kind == 4u) {
        bool custom = kind == 4u;
        // The cover field is the construction period on kind 10 walls.
        uint age = custom ? 0u : coverOf(code);
        bool paris = age == 0u && (style.x & 0x10000000u) != 0u;
        bool london = age == 0u && (style.x & 0x20000000u) != 0u;
        bool period=(paris||london) && !curtain && !industrial;
        float endX = detail == 4095u || custom ? 1.e5 : float(detail) * .125;
        float skyView = custom ? 1. : streetSky(n, st.y, dist);
        ao *= skyView;
        rough = curtain ? .39 : finish == metalWall ? .48 : .79;
        f0 = curtain ? .084 : finish == metalWall ? .068 : .038;
        float rise = home ? 3.05 : industrial ? 5.3 : age == 3u ? 3.58 : age >= 5u ? 4. : 3.73;
        if (!custom)
            rise = uv.z / max(1., floor(uv.z / rise + .5));
        float width = curtain ? 1.27 + .63*variation : (home ? 2.48 : 2.15) + variation * .78;
        reflective=curtain ? mix(.24,.63,character) : mix(.13,.32,variation);
        vec3 bronze=mix(vec3(.062,.057,.052),vec3(.115,.087,.061),variation);
        vec3 cool=mix(vec3(.020,.043,.06),vec3(.067,.116,.11),variation);
        glassColor=character<.24?bronze:cool;
        if (!custom) {
            // Coated glass, bronze spandrel glass and darker clear glazing.
            reflective = curtain ? mix(.228, .482, character) : mix(.084, .168, variation);
            glassColor *= curtain ? .91 : .59;
            if (curtain && (seed & 0x1800u) == 0u)
                glassColor = mix(vec3(.027, .046, .064), vec3(.074, .102, .114), character);
        }
        vec2 unit = vec2(width, max(rise, 1.9));
        vec2 coord = st / unit;
        vec2 cell = floor(coord);
        vec2 q = fract(coord) - .5;
        vec2 aa = clamp(.64 * texel / unit, vec2(.008), vec2(.46));
        bool first = cell.y == 0.;
        bool storefront = first && !home && !industrial && st.y>0.;
        vec2 opening = curtain ? vec2(.472, .40) : home ? vec2(.275, .282) : vec2(.325, .311);
        if (storefront)
            opening = vec2(.435, .404);
        if (industrial)
            opening = vec2(.32, .135);
        if (period && !first)
            opening=vec2(.262,.303);
        if (!period && !home && !industrial && wideBay(code, seed, uv.z))
            opening.x = .457;
        if (!custom && curtain && !first)
            opening = curtainOpening(city, seed);
        // Domestic sash widths agree with the sills generated by
        // Layout in facade_details.cpp. Sliding doors in Japan reach
        // the upper gallery, just above the floor datum.
        bool sash = home && !custom && ((london && finish == brickWall) ||
                                      (city == northAmericaCity && finish == sidingWall));
        bool slider = home && !custom && city == japanCity && !first;
        if (sash)
            opening.x = london ? .198 : .181;
        if (slider)
            opening.y = .363;
        q.y -= industrial ? .24 : slider ? -.047 : .04;
        float show = st.y < 0. ? 0. : 1.;
        float window;
        bool tower = !custom && !period && (!industrial || age != 0u) && !first && st.y > 0. &&
                     (style.x & 0x08000000u) == 0u &&
                     (age != 0u || uv.z >= (curtain ? 24. : 42.));
        if (tower) {
            uint model = towerType(city, age, seed, curtain, home);
            Elevation upper = towerElevation(model, age, endX, paint, ray, n, sun, scale, facing, skyView,
                                             unit, cell, q, opening, rough, direct);
            paint = upper.wall;
            glassColor = upper.coating;
            glassRipple = upper.ripple;
            glass = upper.pane;
            window = upper.window;
            windowTint = upper.tint;
            reflective = upper.reflectance;
            aa = clamp(.64 * texel / unit, vec2(.008), vec2(.46));
        } else {
            float frameMask = box(q, opening + (sash ? .026 : slider ? .024 : .044), aa);
            float pane = box(q, opening, aa);
            float farAmount = smoothstep(.35, 1.8, texel);
            // Leave solid piers on a clipped final bay and around tiny returns.
            float centre = (cell.x + .5) * width;
            if (!custom && !curtain)
                show *= smoothstep(.36, .70, (endX - centre) / max(.3, width * opening.x));
            pane *= show;
            float aperture = pane;
            frameMask *= show;
            if (!custom && !curtain && !storefront && texel < .66) {
                // Parallax from the face of masonry to the recessed glazing.
                vec2 view = vec2(dot(ray, vec3(-n.z, 0., n.x)), ray.y) / max(.21, facing);
                float setback = period ? .207 : industrial ? .058 : .142;
                vec2 offset = clamp(view * setback / unit, vec2(-.23), vec2(.23));
                float visible = box(q + offset, opening, aa);
                pane = mix(pane, min(pane, visible), 1. - smoothstep(.15, .66, texel));
            }
            float inner = band(q.x, .010, aa.x) + band(q.y - .117, .009, aa.y);
            if(period && !first) {
                // Sash rails and narrow painted muntins in a punched opening.
                inner=band(q.x,.008,aa.x)+band(q.y-.055,.012,aa.y);
                if(london)inner+=band(abs(q.x)-.136,.004,aa.x)+band(q.y+.134,.005,aa.y);
            }
            float trim = band(q.y + .49, .024, aa.y);
            window = hash12(cell + vec2(float(seed % 1024u), float((seed >> 10) % 1024u)));
            windowTint = mix(.68 + .52 * window, .94, farAmount);
            // Small deviations at panel edges and floor-to-floor tint changes.
            float floorBand = hash12(vec2(cell.y, float(seed % 1071u)));
            glassRipple = (q * q * q * .052 + vec2(window - .5, floorBand - .5) * .009) * (1. - farAmount);
            windowTint *= mix(.74, 1., smoothstep(.09, .21, floorBand));
            if (!custom) {
                float suite = hash12(vec2(floor(cell.x / 4.), floor(cell.y / 2.)) + float(seed & 1023u));
                float canopy = smoothstep(.0, max(5., .86 * uv.z), st.y);
                windowTint *= (.78 + .22 * skyView) * mix(.82, 1.08, canopy) *
                              mix(.85 + .30 * suite, .98, smoothstep(1.6, 5.6, texel));
            }
            float blind = band(q.y - .28, .045 + .19 * variation, aa.y);
            if (curtain && !custom)
                windowTint = mix(windowTint, .79 + .26 * smoothstep(0., uv.z, st.y), .31);
            if(texel < .34 && !industrial && custom) {
                float group = hash12(vec2(floor(cell.x / 3.), cell.y) + float(seed & 1023u));
                float level = curtain ? mix(group, window, .28) : window;
                float drop = smoothstep(.59, .82, level) * smoothstep(.19-.41*level,.24-.41*level,q.y)*pane;
                float slats=band(fract(st.y*24.)-.5,.13,max(.035,texel*12.));
                inside+=vec3(.139,.127,.103)*drop*(1.-.47*slats);
                windowTint*=1.-drop*.23;
            }
            windowTint += blind * .27 * step(.76, window) * (1. - farAmount);
            float lip = box(q + vec2(.0, .035), opening + vec2(.053, .042), aa);
            float border = clamp(lip - pane, 0., 1.) * (1. - farAmount) * show;
            vec3 wall=paint;
            if(curtain) {
                // Match the spandrel panels to each curtain wall, from dark
                // anodised frames through green-grey glass to pale aluminium.
                wall=mix(glassColor*mix(.40,1.4,variation),paint*.63,smoothstep(.30,.76,character));
                if (!custom) {
                    float metal = .18 + .52 * smoothstep(.51, .96, variation);
                    wall = mix(glassColor * 1.36, paint * .68, metal);
                    if (city == yorkCity && (seed & 0x6000u) == 0u) wall *= .76;
                }
                float rib=band(q.x+.469,.027,aa.x);
                wall*=.84+.26*floorBand+.23*rib;
            }
            if (!home && !industrial && !curtain) {
                float stripe = band(fract(coord.x * .33333) - .5, .028, aa.x * .5);
                wall *= .90 + .1 * floorBand - .18 * stripe;
            }
            if (home && custom) {
                // Painted siding and shallow window recesses.
                float wood = band(fract(st.y * 4.) - .5, .12, max(.025, texel * 2.));
                wall *= 1. - .18 * wood * (1. - smoothstep(.03, .22, texel));
            }
            wall *= 1. - .18 * trim * (1. - farAmount);
            if (!custom) {
                if (city == alpineCity && st.y < 0.) {
                    finish = stoneWall;
                    wall = mix(vec3(.259, .236, .209), vec3(.414, .399, .363), smoothstep(-.85, -.8, st.y));
                }
                if (!curtain)
                    wall = wallScan(wall, finish, st, vec2(character, variation), texel, n, sun, pane, rough, direct);
                wall = frontageDetail(wall, code, seed, q, aa, cell, opening, st, texel, dist, uv.z - st.y, first, curtain);
            }
            wall *= 1. - .49 * border;
            if (period && texel < 1.3) {
                // Limestone courses, shallow architraves, deep reveals and
                // water streaks below sills. Use the same bays as the ironwork.
                float close=1.-smoothstep(.22,1.3,texel);
                float width = sash ? opening.x+.035 : .306;
                float lintel=band(q.y-.354,.032,aa.y)*band(q.x,width,.018+aa.x);
                float sill=band(q.y+.351,.021,aa.y)*band(q.x,width,.03+aa.x);
                vec2 stone=st*vec2(.94,2.);
                stone.x+=fract(floor(stone.y)*.5);
                vec2 mortar=abs(fract(stone)-.5);
                float joints=max(band(mortar.x-.49,.009,texel*.56),band(mortar.y-.49,.012,texel));
                float wash=lattice(st*vec2(3.,.27)).x;
                float dark=band(q.y+.39,.042,aa.y)*step(abs(q.x),.313);
                wall*=1.+close*(.14*wash-.14*joints-.29*dark+.19*sill+.14*lintel);
                wall*=1.-.093*band(q.y+.48,.026,aa.y);
                wall=mix(wall,vec3(.74,.68,.55),.25*lintel*close);
                reflective=.084+.077*variation;
                glassColor=mix(vec3(.029,.033,.032),vec3(.067,.084,.084),character);
            }
            vec3 trimPaint = curtain ? vec3(.078, .103, .118) : paint * 1.27;
            if(period){
                float bevel=clamp((q.x+q.y)*1.14,-.4,.4);
                trimPaint=paint*(.86+bevel);
                wall=mix(wall,paint*1.30,border*.31);
                if (finish == brickWall)
                    trimPaint = mix(vec3(.46, .424, .356), vec3(.094, .081, .067), step(.73, character));
            }
            if (!custom && !period && !curtain) {
                float frameTone = step(.5, character);
                trimPaint = mix(vec3(.083, .092, .096), vec3(.446, .439, .413), frameTone);
                if (city == yorkCity && finish == brickWall)
                    trimPaint *= .56;
            }
            float reveal = clamp(aperture-pane,0.,1.);
            if (sash || slider) {
                // The jamb belongs to the wall. Keep the narrow painted
                // casing on the face even at glancing angles.
                trimPaint = slider ? mix(vec3(.052,.049,.047),vec3(.293,.294,.274),character) :
                            mix(vec3(.488,.445,.375),vec3(.723,.688,.587),character);
                wall = mix(wall,paint*.38,reveal*(1.-farAmount));
            }
            float field = sash || slider ? aperture : pane;
            wall = mix(wall,trimPaint,clamp(frameMask-field,0.,1.)*(1.-farAmount));
            wall = mix(wall, vec3(.119, .121, .125), band(st.y - .11, .22, texel));
            if (!custom) {
                float crown = uv.z - st.y;
                wall *= 1. - .23 * band(crown - .29, .09, texel);
                wall = mix(wall, paint * 1.14, band(crown, .13, texel));
                if (crown < .23)
                    pane = 0.;
                if (period || (city == yorkCity && finish == stoneWall)) {
                    float banding = band(crown - .52, .115, .045 + .54 * texel);
                    wall *= 1. - .38 * banding * (1. - smoothstep(.65, 2.4, texel));
                }
            }
            paint = wall;
            if (!custom && (curtain || storefront)) inner = 0.;
            glass = mix(pane * (1. - .79 * clamp(inner, 0., 1.) * (1. - farAmount)),
                        4. * opening.x * opening.y * show, farAmount);
        }
        float transmission = 1.;
        if (!custom && !industrial)
            windowDetail(q, aa, cell, unit, opening, ray, texel, dist, show, lit, tower,
                         paint, glass, inside, windowTint, reflective, glassColor, transmission);
        gloss = custom ? glass : 0.;
        if (!custom)
            ao *= mix(.87, 1.04, smoothstep(.2, max(6., .53 * uv.z), st.y));
        if (texel < .30 && glass > .05 && !industrial) {
            vec3 interiorColor = room(clamp(.5 + .5 * q / opening, 0., 1.), ray, n, window, texel);
            inside += interiorColor * (1. - smoothstep(.095, .30, texel)) * (storefront?.21:.084);
        }
        // Electric light remains visible on shaded office floors in the day.
        bool office = tower && !home && !industrial;
        if (office && glass > .001)
            emission = officeGlow(cell, seed, glass, transmission, texel, night);
        if (night > 0.) {
            if (!office) emission = night * transmission *
                interior(cell, seed, home, curtain, storefront, glass, smoothstep(.75, 3.8, texel));
            float spill = exp(-.14 * max(st.y, 0.));
            emission += night * paint * vec3(.067, .038, .016) * spill;
            if(storefront && texel<.28) {
                // Display bays: recessed shelving seen through the glass,
                // with ceiling strips and darker frames at the street.
                float slope=dot(ray,vec3(-n.z,0.,n.x))/max(.32,facing);
                vec2 back=vec2(q.x-.18*slope,q.y+.23*ray.y/max(.32,facing));
                float x=fract(back.x*4.+window);
                float lamp=band(back.y-.29,.023,aa.y);
                float counter=1.-smoothstep(-.11,-.061,back.y);
                float shade=band(x-.5,.27,.026+aa.x*3.)*(1.-smoothstep(-.16,.13*window,back.y));
                float blinds=band(fract(back.y*6.)-.5,.085,.026+aa.y*2.);
                float rack=clamp(.99-.54*counter-.37*shade-.29*blinds,.16,.97);
                emission*=mix(.95,rack,1.-smoothstep(.14,.28,texel));
                emission+=night*glass*vec3(1.,.65,.38)*(.021+.40*lamp)*(.53+window);
            }
        }
        ao *= mix(.48, 1., smoothstep(.2, home ? 3.8 : 8., st.y));
    } else if (kind == 11u || kind == 12u) {
        paint = roofSurface(kind, code, detail, seed, uv, texel, rough, f0, n);
        direct = max(0., dot(n, sun));
    } else if (kind == 13u) {
        paint = gableFinish(paint, code, seed, uv, texel, detail);
    } else if (kind == 14u || kind == 15u) {
        paint = rooftopUnit(kind, detail, uv, variation, texel, n.y, rough);
    } else if (kind == 42u || kind == 43u) {
        if (kind == 42u)
            paint = paintedBoards(paint,origin,n,texel);
        else
            paint = shingleCover(paint,origin,n,texel,rough);
        direct = max(0.,dot(n,sun));
        building = true;
    } else if (kind == 46u) {
        paint = addressPlate(style.x, st, texel);
        specular = .22;
    } else if (kind == 45u) {
        paint = paving(paint, origin, st, n, texel);
        building = true;
    } else if (kind == 44u) {
        parlor(st,paint,ray,n,texel,night,inside,emission,windowTint,glassRipple);
        glassColor = vec3(.027,.045,.052);
        reflective = .36;
        glass = .986;
        gloss = .81;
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
            // The landmark pane colours describe a fixture's chromaticity.
            // Match radiance through those windows to the occupied rooms
            // on the surrounding blocks as their blinds become unresolved.
            float occupied = .58 + .42 * smoothstep(-.26, .0, solar);
            float power = occupied * (.071 + .212 * panel) * (1. - .62 * roller);
            float suite = hash12(vec2(floor(origin.y * .24),floor(st.x*.31)));
            power *= .62 + .42*suite;
            emission = paint * night * power * mix(.67,1.,detail);
            paint = vec3(.078, .143, .18);
        }
    } else if (kind == 1u) {
        glass = .90;
        gloss = 1.;
        windowTint = .88;
    } else if (kind == 34u) {
        paint = seed == 0x504d0000u ? unionFlag(uv.xy, texel) : signalEnsign(uv.xy, texel);
        ao = .86;
        direct = .18 + .73 * abs(dot(sun,n));
    } else if (kind == 41u) {
        float glint = pow(.5 + .5 * sin(uv.z * 2.39), 5.) * (1. - smoothstep(.022, .18, texel));
        direct = .36 + .36 * glint;
        paint *= .63 + glint;
        ao = .94;
        emission = night * paint * .06;
    } else if (kind == 40u) {
        uint surface = style.x >> 24u;
        if (surface == 1u || surface == 2u) {
            paint = carvedStone(paint, uv, n, texel);
            direct = max(0., dot(n, sun));
            if (surface == 2u) {
                float entry = arcadeLight(uv, reflect(ray, n), texel);
                float sheen = .036 + .515 * pow(1. - facing, 3.);
                emission = sky * (.46 * sheen * entry);
                emission += paint * vec3(.057, .025, .011) * (.44 + night);
                ao *= .42;
            }
        } else if (n.y > .5) {
            paint = herringbone(paint, uv.xz, texel);
        } else {
            paint = encausticTile(paint, uv.xy, texel, n.y < -.5);
            emission = paint * vec3(.107, .057, .027) * (.59 + .41 * night);
            specular = .17;
        }
    } else if (kind == 39u) {
        float facingSun = dot(n, sun);
        direct = .13 + .56 * abs(facingSun);
        ao = .72;
    } else if (kind == 38u) {
        paint = weatheredMasonry(paint, origin, n, texel);
        direct = max(0., dot(n, sun));
    } else if (kind == 35u) {
        paint = ashlarWall(paint,origin,n,texel);
    } else if (kind == 2u) {
        specular = .12;
    } else if (kind == 3u) {
        paint *= 1. + .1 * lattice(st * 1.8).x;
    } else if (kind == 5u || kind == 6u) {
        emission = (kind == 6u ? vec3(1.7, .016, .008) : paint * 1.8) *
                   (.07 + night + .55 * max(weatherRain(),snowfall()));
    } else if (kind == 23u) {
        // Active signal lenses and public transport destination panels.
        emission = paint * (1.45 + night * .75);
        paint *= .35;
    }
    if (night > 0.)
        emission += night * (floodLight(origin, n, paint, kind) +
                             landmarkLight(origin,n,paint,kind,seed,uv));
    if(n.y>.44 && kind!=5u && kind!=6u && kind!=23u && !(kind == 40u && style.x >> 24u == 2u)) {
        float wet=weatherRain()*n.y;
        float dust=snowfall();
        paint*=1.-.32*wet;
        if (building) {
            rough = mix(rough, .26, wet);
            f0 = mix(f0, .067, wet);
        } else specular+=.34*wet;
        if(dust>0.){
            float patches=lattice(origin.xz*.108).x;
            float retained=smoothstep(.36,.88,n.y+.33*patches);
            float coverage=smoothstep(0.,.81,dust)*retained;
            paint=mix(paint,vec3(.79,.83,.86)*(1.+patches*.097),.93*coverage);
            if (building) rough = mix(rough, .86, coverage);
        }
    }
    vec3 ambient = sky * ao + groundFill(origin.y,solar);
    vec3 light = ambient + sunColor * (direct * lit);
    vec3 base = paint * light;
    vec3 r = reflect(ray, n);
    if (glass > 0.) {
        vec3 tangent = vec3(-n.z, 0., n.x);
        vec3 shiny = normalize(r + tangent * glassRipple.x + vec3(0., glassRipple.y, 0.));
        vec3 refl =
            reflection(shiny, n, solar, dist, scale) * windowTint * mix(reflective,.92,pow(1.-facing,3.));
        if (gilt)
            refl *= mix(paint, vec3(1.), .046);
        vec3 tint = kind == 1u ? paint : glassColor;
        vec3 pane = refl * (.83 + .17 * lit) + tint * light * (kind == 1u ? .55 : .47);
        pane += inside * facing * (ambient + .075 * sunColor);
        base = mix(base, pane, glass);
    }
    if (dist < 125. && lighting.bounds.w > 0. && kind == 10u)
        base += localLight(origin, n, ray, weatherRain(), .32, paint * .51);
    if (building && lit > 0.) {
        // Integrate a wider distribution of pane normals as individual
        // windows become unresolved. The shadow atlas stops at low sun.
        // Below that, mask specular sunlight near the local urban horizon
        // instead of reflecting the whole reddened disk across a block.
        float broad = .21 * smoothstep(.12, 1.85, texel);
        float horizon = sun.y + sqrt(max(0., 2. * origin.y / 6371000.));
        float sunView = smoothstep(.0, .052, horizon);
        float highlight = buildingSpecular(ray, n, sun, clamp(rough + broad, .22, 1.), f0);
        if (glass > .01) {
            float film = buildingSpecular(ray, n, sun, .22 + broad, curtain ? .074 : .042);
            highlight = mix(highlight, film, glass);
        }
        base += sunColor * lit * sunView * highlight;
    }
    float glint = max(.0, dot(r, sun));
    base += sunColor * lit * (specular * pow(glint, 68.) + gloss * pow(glint, 360.) * .95);
    color = displayColor(aerialPerspective(base + emission, ray, dist * .001, origin.y * .001, 1.));
    if (temporalScene && color.a == 1. && dist < 600.)
        color.a = localY(emission) > localY(base) ? skipLocalLight :
                  diffuseHint(paint, paint * sunColor * (direct * lit), base + emission);
    if (temporalScene && glass>.04 && dist<185.)
        color.a=-glass * (.31 + .37 * (1.-facing)) * (1.-.58*night);
}
