#ifndef FROG_CITY_LIGHT
#define FROG_CITY_LIGHT
// A few adjacent panes share a room. Tenants and whole floors switch
// independently. Integrate the openings once they become subpixel.
vec3 interior(vec2 cell, uint seed, bool home, bool office, bool storefront, float pane, float farAmount) {
    float key = float(seed % 1021u);
    float floorSeed = hash12(vec2(cell.y, key));
    vec2 suite = vec2(floor((cell.x + floorSeed * 2.) / (office ? 4. : 2.)), cell.y);
    float building = hash12(vec2(key, float((seed >> 10) % 829u)));
    float tenant = hash12(suite + vec2(key, 13.));
    // Office occupancy is clustered into suites. Many offices have gone
    // entirely dark at night, even where an adjoining block is still busy.
    float dusk = smoothstep(-.25, .01, frame.sun.y);
    float occupied = smoothstep(.15,.87,building);
    float fraction=storefront?.635:home?.064+.211*building:.052+.383*occupied;
    if (!home && !storefront) fraction *= .73+.27*dusk;
    if (office)
        fraction *= mix(.143, 1.56, smoothstep(.167, .58, floorSeed));
    float lit = smoothstep(.96, 1.04, tenant + fraction);
    float warm = hash12(suite.yx + vec2(281., key));
    float temp = home ? .80 + .20 * warm : clamp(warm * .83 + .35 * building, 0., 1.);
    vec3 lamp = mix(vec3(.46, .50, .547), vec3(.63, .39, .159), temp);
    float blind = hash12(cell - key);
    // A cleaning crew or reception floor can leave a whole storey lit.
    // Adjacent floors share a tenant more often than two random offices.
    float tenantBand = hash12(vec2(floor(cell.y/3.),key+4.));
    if (office) {
        lit *= smoothstep(.03,.21,tenantBand);
        lit = max(lit,smoothstep(.901,.998,floorSeed)*(.87+.13*tenant));
    }
    float power = (storefront ? 1.1 : home?.44:.82) * (.16 + .84 * blind);
    if (office)
        power *= (.68 + .72 * tenantBand) * (.71 + 1.29*smoothstep(.41,.94,floorSeed));
    vec3 nearLight = lamp * lit * power;
    // When glazing is subpixel, retain the energy of a suite rather than
    // replacing each storey with a dim, flat band. Vary the lit core and
    // the darker perimeter together as neighbouring tenants turn in.
    float block = hash12(floor(cell / vec2(5., 2.)) + key);
    vec3 farLight = mix(vec3(.197,.211,.238), vec3(.26,.183,.071),home ? .93 : .27+.54*building);
    float suiteMean = mix(fraction,lit,.48);
    farLight *= suiteMean * (.21 + 1.53 * block) * (home ? .59 : 1.);
    if (office)
        farLight *= .54 + .98*tenantBand;
    return pane * mix(nearLight, farLight, farAmount);
}

// Keep the visible floodlights and their planar reflections on one
// radiometric scale. Tagged limestone panels carry site metres so the
// fixtures stay on their bays as the active chart moves.
vec3 landmarkLight(vec3 p, vec3 n, vec3 paint, uint kind, uint seed, vec3 local) {
    if (seed == 0x59430000u)
        return paint*paint*vec3(.39,.36,.34);
    if (seed == 0x594f0000u) {
        // Yoyogi upper setbacks. Individual heads on each ledge, with
        // a soft white core where the adjacent blue and pink beams meet.
        float h=local.y;
        vec2 size=h<181.7?vec2(9.65,12.):h<196.4?vec2(6.605,8.725):vec2(3.72,4.30);
        float y=max(.0,h-(h<181.7?166.6:h<196.4?181.7:196.4));
        vec2 plan=mat2(.9792228,.2027873,-.2027873,.9792228)*local.xz/size;
        float u=abs(n.x)>abs(n.z)?plan.y:plan.x;
        float across=abs(u)/.58;
        float axis=min(across,abs(1.-across));
        float w=.12+.046*y;
        float beam=exp(-axis*axis/(w*w))*(1.-exp(-.82*y))/(1.+.006*y*y);
        vec3 blue=vec3(.036,.139,.64),rose=vec3(.57,.056,.55);
        vec3 light=mix(blue,rose,smoothstep(167.,215.,h)*.81+.19*(1.-smoothstep(.15,.91,across)));
        return (.064+beam)*paint*light*1.06;
    }
    if (seed == 0x54420000u && (kind == 0u || kind == 2u)) {
        // Tower Bridge. The high crossings have white latticework. Lights
        // on the cutwaters pick out the lower stonework and arched gates.
        float h = p.y;
        float z = abs(local.y);
        bool gate = z>82.;
        float pier = abs(z-(gate ? 138.7 : 41.3));
        if (kind == 2u) {
            // White lamps follow the outer chords. The dark braces
            // between them and the gilded crest get indirect light.
            float chalk = smoothstep(.34,.69,paint.b)*smoothstep(.47,.73,paint.r);
            float powder = smoothstep(.46,.78,paint.b)*smoothstep(.16,.29,paint.r);
            float crossing = (1.-smoothstep(32.,37.,z))*smoothstep(43.,46.,h);
            float edge = 1.-smoothstep(.12,.41,abs(h-46.31));
            float top = 1.-smoothstep(.065,.32,abs(h-51.26));
            float chord = max(.51*powder, chalk)*smoothstep(9.60,9.78,abs(local.x));
            vec3 steel = vec3(.0028,.0046,.0092) * (.76+.24*abs(n.x));
            vec3 chain = mix(steel,vec3(.95,1.19,1.31),chord);
            vec3 walk = mix(vec3(.008,.010,.018),vec3(.7,.86,1.05),max(edge,.37*top));
            if (z < 1.58 && h > 47.23 && h < 50.19 && abs(local.x) > 9.42)
                walk += vec3(.47,.39,.12);
            float lip = (1.-smoothstep(.093,.29,abs(h-15.02))) * chalk;
            vec3 deck = mix(vec3(.008,.016,.093),vec3(.73,.89,.92),lip);
            deck = mix(deck, vec3(.96,.69,.21)*chalk, smoothstep(42.,57.,z));
            vec3 truss = mix(mix(deck,chain,smoothstep(15.,18.,h)),walk,crossing);
            truss *= 1.-.74*smoothstep(11.,17.5,abs(local.x));
            float spire = smoothstep(50.,54.,h);
            return mix(truss,paint*vec3(.14,.14,.16),spire)*(.29+.71*abs(n.x));
        }
        float rise = max(.0,h-13.);
        float projector = ((pier-3.41)/(.67+.132*rise));
        float aperture = exp(-projector*projector);
        float beam = (.072+.89*aperture)/(1.+rise*rise*.0026);
        // Masonry ledges screen narrow horizontal strips from the
        // upward beam. Light from the opposite tower catches the returns.
        float course = fract((h-16.)/6.91);
        float sill = smoothstep(.0,.15,course)*(1.-smoothstep(.83,1.,course));
        float returnLight = .054+.73*abs(dot(n.xz,vec2(.923144,.385102)));
        float relief = .56+.52*sill;
        float wash = (.14+.24*exp(-abs(h-36.)*.068))*relief;
        vec3 flood = gate ? vec3(.17,.15,.16) : vec3(.416,.324,.98);
        vec3 face = flood * paint * (beam + wash) * returnLight;
        face *= 1.-.83*smoothstep(42.,55.,h);
        float edge = smoothstep(3.1,5.6,pier);
        face *= 1.-.63*edge;
        float plinth = smoothstep(12.52,14.23,h);
        float blue = exp(-.75*abs(h-12.7))*aperture;
        vec3 stone = vec3(.009,.012,.035)*(.17+blue);
        return mix(stone,face,plinth);
    }
    if (kind == 2u && seed == 0x45590000u) {
        // Broad washes on the truss. The chord bulbs use the lamp finish.
        float rim = smoothstep(40.,58.,length(local.xy));
        return vec3(.42,.022,.196) * (.29+.71*abs(n.z)) * (.42+.73*rim);
    }
    if (kind != 35u)
        return vec3(0.);
    float shaft = smoothstep(15.,24.,p.y);
    float incidence = .58 + .42 * abs(dot(n.xz,vec2(.74,.67)));
    vec3 flood = vec3(.206,.155,.088);
    if (seed == 0x43480000u) {
        // County Hall. Luminaires on the plinth illuminate the masonry
        // between the windows. Beams widen with height and end at the eaves.
        float along = dot(local.xz,vec2(-.189095,.981959));
        float bay = abs(fract((along + .6) * .25)-.5);
        float h = max(.0,local.y-1.6);
        float offset = bay / (.073+.017*h);
        float pool = exp(-offset*offset) / (1.+.011*h*h);
        float base = .38 + .66*exp(-abs(h-5.)*.208);
        vec3 led = mix(vec3(.18,.047,.63),vec3(.024,.177,.56),smoothstep(-110.,-58.,along));
        flood = led*(base+1.96*pool) + vec3(.006,.065,.18)*smoothstep(12.,23.,h);
        flood += vec3(.47,.32,.14) * exp(-abs(h-4.)*1.4)*pool;
        shaft = .86;
    } else if (seed == 0x504d0000u) {
        float low = exp(-abs(local.y-6.)*.133);
        flood = vec3(.49,.251,.063) * (.83+1.6*low);
        float along = abs(fract(local.z*.206)-.5);
        float shafts = exp(-along*along*13.);
        incidence *= .62 + .60*shafts;
        shaft = .47+.53*shaft;
    }
    return flood * paint * incidence * (.23+.77*shaft);
}

vec3 floodLight(vec3 p, vec3 n, vec3 paint, uint finish) {
    if (finish == 2u && paint.r > paint.b * 3. && p.y > 12.) {
        // Vermilion tower shafts are lit at the base and just above the road.
        float up = max(0., p.y - 74.);
        float beam = exp(-abs(p.y - 22.) * .041) + smoothstep(65., 82., p.y) * exp(-.011 * up);
        return paint * (.028 + .32 * beam) * (.63 + .37 * abs(n.z));
    }
    if (finish == 3u)
        return vec3(.026, .014, .007);
    return vec3(0.);
}
#endif
