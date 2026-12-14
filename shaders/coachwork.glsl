#ifndef FROG_COACHWORK
#define FROG_COACHWORK
// Street traffic only. The low 24 bits of the tint are sRGB. Above
// those, StreetLife tags unattended cars and the steering position.
vec3 coachworkNormal() {
    if ((style.z == 27u || style.z == 28u) && normal.y > -.91) {
        float d = dot(uv.xy, uv.xy);
        return vec3(2. * uv.x, 1. - d, 2. * uv.y) / (1. + d);
    }
    return normalize(normal);
}

// A rounded aperture, expressed in local pane coordinates. Clamp the
// transition width for thin strips and for nearly edge-on views.
float insetPane(vec2 p, vec2 halfSize, float radius, float aa) {
    vec2 d = abs(p) - halfSize + radius;
    float edge = min(max(d.x, d.y), 0.) + length(max(d, 0.)) - radius;
    return 1. - smoothstep(-aa, aa, edge);
}

// Project the far window, seats, glazing frit and dashboard onto different
// planes. Their relative motion should be visible from a pavement camera
// even in the absence of a modelled cabin behind the opaque depth pass.
vec3 cabin(vec2 p, uint part, vec2 view, float aa, vec3 light, float night) {
    bool bus = part >= 5u && part != 8u;
    bool door = part == 9u;
    bool front = part == 1u || part == 6u, rear = part == 2u;
    bool driver = (style.y & 0x80000000u) == 0u;
    bool right = (style.y & 0x40000000u) != 0u;
    float variation = float((style.y >> 24u) & 15u) / 15.;
    float steering = right ? .25 : .75;
    vec2 seat = p + (bus ? vec2(.29, .44) : vec2(.24, .49)) * view;
    vec2 farSide = p + (bus ? vec2(.93, .89) : vec2(.67, 1.16)) * view;
    float window = insetPane(farSide - .5, vec2(.434, .301), .114, aa + .03);
    float pillar = band(fract(farSide.x + .71) - .5, .048, aa + .014);
    float transmission = window * (1. - .78 * pillar);
    transmission *= .53 + .47 * smoothstep(.24,.82,farSide.y);
    transmission *= 1. - .39 * band(farSide.y-.39,.086,.044+aa);
    float dash = 1. - smoothstep(.04, bus ? .145 : .27, p.y + .07 * view.y);
    float obstacle, mirror = 0., person = 0., glow = 0.;
    if (front || rear) {
        vec2 pair = vec2(abs(seat.x - .5) - .252, seat.y + .04 * (variation-.5));
        obstacle = insetPane(pair - vec2(0., .44), vec2(.079, .117), .059, aa);
        obstacle = max(obstacle, insetPane(pair, vec2(.151, .338), .099, aa));
        if (front) {
            if (bus)
                obstacle *= 1. - smoothstep(.12,.19,abs(seat.x-steering));
            mirror = insetPane(p - vec2(.5, .852), vec2(.077, .042), .017, aa);
            mirror = max(mirror, box(p - vec2(.5, .94), vec2(.015,.066), vec2(aa)));
            if (driver) {
                vec2 head = seat - vec2(steering+.031*(variation-.5), .498+.071*variation);
                float face = length(head * vec2(1.24 - .92 * head.y, .59));
                person = 1. - smoothstep(.076 - aa, .076 + aa, face);
                obstacle = max(obstacle, insetPane(head + vec2(0., .255), vec2(.139, .172), .121, aa));
                float wheel = length((p - vec2(steering, .091)) * vec2(1., .61));
                mirror = max(mirror, band(wheel - .103, .011, aa));
            }
            if (bus) {
                float rail = band(p.x + view.x*.1 - (right ? .43 : .57), .007,aa);
                glow = (.004 + night*.059) * (.33+rail);
                mirror = max(mirror,.78*band(p.y-.891,.074,aa));
            }
        }
    } else {
        // Buses have two successive rows of seat backs and, at night,
        // a recessed ceiling light. Side glass sees a single head restraint.
        float bay = float(part);
        float shift = fract(.371 * bay + variation);
        float row = part == 7u ? 4. : 2.;
        vec2 back = bus ? vec2(fract(row * seat.x + .37 * shift) - .5, seat.y + .038 + .163 * shift) :
                          vec2(seat.x - .5 + .31 * (seat.y - .46), seat.y);
        obstacle = insetPane(back - vec2(0., .16), vec2(bus ? .328 : .086, .27), .052, aa);
        obstacle = max(obstacle, insetPane(back - vec2(0., .471), vec2(.091,.123), .04, aa));
        if (bus) {
            float rail = band(fract(farSide.x + .23 + .57 * shift) - .5, .012, aa);
            float strip = band(farSide.y - .811, .014, aa);
            glow = (.0049 + .059 * night) * (.23 + strip + .73 * rail);
            obstacle = door ? .0 : insetPane(back - vec2(.0,.115),vec2(.384,.245),.088,aa);
            if (shift > .53 && !door) {
                vec2 head = seat - vec2(.67 * shift, .502+.13*(shift-.5));
                person = insetPane(head,vec2(.076,.097),.076,aa);
                obstacle = max(obstacle,insetPane(head+vec2(0.,.233),vec2(.124,.154),.096,aa));
            }
            transmission *= 1.-.81*rail;
        } else if ((part == (right ? 8u : 3u)) && driver) {
            person = insetPane(seat - vec2(.435, .566), vec2(.092, .128), .089, aa);
        }
    }
    vec3 seatCloth = vec3(.026, .032, .036);
    vec3 through = mix(vec3(.068, .079, .08), vec3(.239, .287, .235), transmission);
    through = mix(through, seatCloth, max(obstacle, dash));
    through = mix(through, vec3(.078,.061,.046), person);
    through *= 1. - .44 * smoothstep(.73,.98,p.y);
    through *= 1. - .82 * mirror;
    if (rear || part == 4u)
        through *= .45;
    return through * light + vec3(.69,.81,.84) * glow * (1. - obstacle);
}

// The annular sidewall and shoulder remain visible from oblique angles.
// Integrate the spokes as they become smaller than a pixel.
vec3 roadWheel(vec2 p, vec3 light, vec3 shine, float pixel) {
    float r = length(p);
    float angle = atan(p.y, p.x + .00001);
    float spokes = float(style.x >> 25u);
    float aa = clamp(1.78 * pixel, .004, .25);
    float count = max(5., spokes);
    float blade = abs(fract(angle * (count / TAU) + .074 * r + .5) - .5);
    float cut = mix(.26, .109, smoothstep(.19, .53, r));
    float da = clamp(aa * count / (TAU * max(.2, r)), .01, .49);
    float opening = smoothstep(cut - da, cut + da, blade);
    opening *= smoothstep(.186 - aa, .236 + aa, r) * (1. - smoothstep(.544 - aa, .58 + aa, r));
    bool steel = count > 11.;
    if (steel) {
        // Pressed steel wheels have small round holes and a deep centre.
        opening = 1. - smoothstep(.062 - aa,.062 + aa,length(vec2(r-.443,blade*.249)));
    } else if (count < 8.) {
        float split = band(blade,.031,da) * smoothstep(.24,.34,r) * (1.-smoothstep(.53,.57,r));
        opening = max(opening,split);
    }
    float rim = band(r - .634, .018, aa);
    float lug = length(vec2(r - .134, .167 * (fract(angle * (5. / TAU)) - .5)));
    float bolt = 1. - smoothstep(.023 - aa, .023 + aa, lug);
    float machining = .5 + .5 * cos(angle * count - .48);
    float detail = 1. - smoothstep(.05, .205, aa);
    float face = .349 + detail * (.275 * machining + .254 * rim - .231 * bolt);
    if (steel)
        face *= .58 + .52 * band(r-.25,.042,aa);
    face *= .84 + .28 * p.y;
    vec3 alloy = light * face + shine * (.164 + .387 * rim);
    vec3 disc = light * (.021 + .051 * band(r - .417, .044, aa));
    alloy = mix(alloy, disc, mix(.31, opening, detail));
    alloy *= 1. - .75 * band(r - .077, .013, aa);
    float lip = band(r - .734, .014, aa) + .63 * band(r - .91, .013, aa);
    float rubber = .014 + .009 * p.y + .008 * lip + .013 * band(r - .832, .082, aa);
    return mix(alloy, light * rubber, smoothstep(.671 - aa, .676 + aa, r));
}

// Light guide around a dark reflector bowl with a small projector inside.
// Rear lenses have their own segmented emitter and a clear reversing strip.
vec3 roadLens(vec2 p, uint part, vec3 light, vec3 shine, float pixel, float power) {
    float aa = clamp(pixel * 4.33, .004, .24);
    bool rear = part == 2u || part == 4u;
    bool round = part == 3u;
    float shell = insetPane(p - .5, vec2(.496,.478), round ? .472 : .113, aa);
    float guide = insetPane(p - .5, vec2(.444,.36), round ? .352 : .121, aa);
    guide -= insetPane(p - .5, vec2(.409,.257), round ? .252 : .08, aa);
    vec3 reflector = vec3(.084,.092,.107) * light + .23 * shine;
    vec3 lamp;
    if (rear) {
        if (part == 4u) p=p.yx;
        float white = insetPane(p - vec2(.278,.484), vec2(.158,.106), .037, aa);
        float facets = .83 + .17 * cos(61. * p.x) * (1. - smoothstep(.024,.14,aa));
        lamp = vec3(.418,.006,.002) * light + .047 * shine;
        lamp += vec3(1.7,.013,.004) * facets * (.079 + .52 * guide) * (.011 + power);
        lamp = mix(lamp,.49 * light + .37 * shine,white);
    } else {
        float separation = part == 5u ? .184 : .125;
        float x = part == 5u ? .47 : .286;
        vec2 q = round ? p - .5 : vec2((abs(p.x - x)-separation) * (part == 5u ? 1.6 : 3.73),p.y-.46);
        float r = length(q);
        float projector = 1. - smoothstep(.158 - aa, .158 + aa, r);
        float bowl = band(r - .229, .062, aa);
        float silver = clamp(.118 + .48 * p.y + .49 * bowl - .176 * projector, .08, .89);
        lamp = reflector * silver + (.061 + .31 * bowl) * light;
        lamp += vec3(.65,.81,.95) * light * band(p.y-.789,.026,aa);
        guide *= round ? 1. : smoothstep(.31,.66,p.y) + .21;
        lamp += vec3(.86,.93,1.) * (.46 * guide + 1.07 * projector) * (.011 + power);
        if (!round) {
            float marker = insetPane(p - vec2(.921,.505),vec2(.034,.208),.034,aa);
            lamp = mix(lamp, vec3(.49,.133,.007) * (light + .019), marker);
        }
    }
    vec3 frameColor = round ? (.46*light + .54*shine) : light * .019;
    return mix(frameColor, lamp, shell);
}

// A six-character synthetic registration. Resolve solid rows of type as
// they approach one pixel and then integrate the whole line. The plate
// stays fixed while the car moves, changes heading or crosses a tile.
vec3 registration(vec2 p, uint part, vec3 light, float px) {
    const uint letters[18] = uint[](0x7b6fu, 0x74b2u, 0x79cfu, 0x73cfu, 0x13edu, 0x73e7u, 0x7be7u, 0x124fu, 0x7befu, 0x73efu, 0x5beau, 0x6baeu, 0x3923u, 0x6b6eu, 0x79a7u, 0x5bedu, 0x7924u, 0x5baeu);
    bool yellow = part >= 3u || (part == 2u && (style.y & 0x20000000u) != 0u);
    vec3 paint = yellow ? vec3(.84,.398,.011) : vec3(.78,.792,.712);
    uint key = style.y & 0x0fffffffu;
    key ^= key >> 13u;
    key *= 0x7feb352du;
    key ^= key >> 16u;
    vec2 q = vec2(28.,-7.1) * (p - .5) + vec2(11.5,2.5);
    q.x += q.x < 7.5 ? .68 : -.68;
    int i = clamp(int(q.x * .25),0,5);
    q.x -= 4. * float(i);
    uint digit = i < 2 ? 10u + ((key >> (3*i)) & 7u) : (key >> (5*i)) % 10u;
    ivec2 bin = clamp(ivec2(floor(q)),ivec2(0),ivec2(2,4));
    float ink = float((letters[digit] >> (3*bin.y+2-bin.x)) & 1u);
    float aa = clamp(28. * px,.05,.49);
    ink *= box(q-vec2(1.5,2.5),vec2(1.49,2.49),vec2(aa));
    float blur = smoothstep(.005,.022,px);
    ink = mix(ink,.421 * box(p-.5,vec2(.433,.29),vec2(.047)),blur);
    bool euro = (style.y & 0x10000000u) != 0u;
    if (euro && abs(p.x-.5)>.447)
        paint = vec3(.003,.033,.221);
    return mix(paint,vec3(.012,.013,.017),ink) * (light + .014);
}

vec4 coachwork(vec3 ray, vec3 n, float dist, float lit, vec3 sunColor, vec3 sky, vec3 paint) {
    uint kind = style.z & 255u, part = style.x >> 25u;
    bool glazing = kind == 25u, metal = kind == 28u, lamp = kind == 30u;
    float wet = weatherRain(), snow = snowfall(), solar = frame.sun.y;
    float day = smoothstep(-.095,.093,solar);
    float px = 2. * frame.upTan.w * dist / frame.viewport.y;
    float facing = clamp(abs(dot(n,ray)), .025, 1.);
    float agl = max(.0,uv.z);
    float street = .41 + .59 * smoothstep(.09,.89,agl);
    float ao = (.66 + .29 * n.y) * street;
    vec3 ambient = sky * ao + vec3(.02,.019,.017) * day;
    vec3 light = ambient + sunColor * (lit * max(.0, dot(n,beamDirection())));
    vec2 view = vec2(0.);
    if (glazing && part > 0u) {
        vec3 tangent = normalize(vec3(n.z,0.,-n.x));
        vec3 vertical = cross(n,tangent);
        view = vec2(dot(ray,tangent),ray.y) / max(.46,facing);
        vec2 bend = (uv.xy-.5) * (part == 1u || part == 2u ? vec2(.37,.142) :
                                 part >= 5u && part != 8u ? vec2(.021,.014) : vec2(.072,.164));
        // Beads remain outside the two arcs swept by the wiper blades.
        if (wet > .06 && px < .014) {
            vec2 p = uv.xy;
            float reach = length(vec2((abs(p.x - .5) - .243) * 2.26, p.y));
            float exposed = part == 1u ? smoothstep(.811,.925,reach) : 1.;
            vec2 cell = p * vec2(67.,38.);
            float seed = hash12(floor(cell));
            vec2 q = fract(cell) - .5;
            float bead = (1. - smoothstep(.019,.087,dot(q,q))) * step(.81,seed);
            bend += q * bead * wet * exposed * (1.-smoothstep(.003,.014,px));
        }
        n = normalize(n + tangent * bend.x + vertical * bend.y);
        facing = clamp(abs(dot(n,ray)), .025, 1.);
    }
    vec3 r = reflect(ray,n);
    float fresnel = pow(1. - facing, 5.);
    float skyShare = smoothstep(-.27,.54,r.y);
    vec3 environment = sky * mix(.17,1.43,skyShare);
    float near = 1. - smoothstep(58.,109.,dist);
    if (near > .0 && kind != 29u && kind != 31u)
        environment = mix(environment,reflection(r,n,solar,dist,px),near);
    vec3 base;
    float roughness = .25 - .057 * wet;
    float f0 = .055;
    if (glazing) {
        vec3 inside = ambient * vec3(.061,.085,.097);
        float aa = clamp(1.3 * px / facing,.006,.17);
        float seal = 1.;
        if (part > 0u && near > 0.) {
            inside = mix(inside,cabin(uv.xy,part,view,aa,ambient * 1.23,1.-day),near);
            seal = insetPane(uv.xy-.5,vec2(.479,.467),.072,aa);
        }
        f0 = .071;
        roughness = .185;
        vec3 reflectionTint = mix(vec3(.81,.93,.94),vec3(.92,.97,1.),fresnel);
        float shine = mix(part == 1u ? .212 : .294,.86,fresnel);
        base = inside * (1. - shine) + environment * reflectionTint * shine;
        base = mix(.018 * ambient + .032 * environment,base,seal);
    } else if (kind == 29u) {
        base = roadWheel(uv.xy,mix(ambient,light,.74),environment,px);
        roughness = .52;
    } else if (lamp) {
        float activation = max(.039+1.-day,.76*max(wet,snow));
        if ((style.y & 0x80000000u) != 0u)
            activation = .0;
        base = roadLens(uv.xy,part,light,environment,px,activation);
    } else if (kind == 31u) {
        if (part > 0u)
            base = registration(uv.xy,part,light,px);
        else {
            float fin = band(fract(uv.y * 8.)-.5,.097,clamp(px*22.,.02,.43));
            base = mix(.016,.062,fin) * light * (.76+.34*uv.y);
        }
        roughness = .78;
        f0 = .014;
    } else if (metal) {
        base = (.36 * light + .91 * environment) * paint;
        f0 = .37;
        roughness = .229;
    } else {
        float luma = dot(paint,vec3(.2126,.7152,.0722));
        float dark = 1. - smoothstep(.057,.49,luma);
        float shine = mix(.067 + .082*dark + .027*wet,.87,fresnel);
        vec3 pigment = paint * (.91 - .091 * wet);
        vec3 flake = ambient * (.014 + .067 * dark) * smoothstep(-.77,.59,r.y);
        base = mix(pigment * light + flake,environment,shine);
    }
    if (dist < 106. && lighting.bounds.w > 0.) {
        vec3 diffuse = glazing || lamp ? vec3(.019) : kind == 29u ? vec3(.026) : paint;
        base += localLight(origin,n,ray,wet,kind == 29u ? .16 : .83,diffuse * .51);
    }
    if (lit > .0 && solar > .0) {
        float rough = roughness + .144 * smoothstep(.016,.193,px);
        base += lit * sunColor * buildingSpecular(ray,n,beamDirection(),clamp(rough,.18,1.),f0);
    }
    if (snow > .0 && n.y > .41 && !glazing && !lamp)
        base = mix(base,vec3(.78,.83,.91) * light,
                   .94 * smoothstep(.0,.8,snow) * smoothstep(.41,.95,n.y));
    return displayColor(aerialPerspective(base,ray,dist*.001,origin.y*.001,1.));
}
#endif
