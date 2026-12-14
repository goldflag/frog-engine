#ifndef FROG_LANDMARK_PANELS
#define FROG_LANDMARK_PANELS

// Opt-in landmark skins, keyed by the high byte of the facade paint.
// Bits 24 and 26 still select apartment / curtain occupancy in mirror.frag.
// Bits 28..30 are the local profiles in manhattan.cpp, bit 31 enables this path.
struct LandmarkSkin {
    vec3 wall, tint, interior, glow;
    float pane, reflectance, attenuation, skyView;
    vec2 ripple;
};
LandmarkSkin landmarkSkin(vec2 metres, vec3 ray, vec3 n, float distanceM, float texel,
                          float night, inout float roughness, inout float direct) {
    uint pattern = (style.x >> 28u) & 7u;
    bool brick = pattern == 0u, piers = pattern == 1u;
    bool ribbon = pattern == 2u, square = pattern == 3u;
    bool flush = pattern >= 4u, louvers = pattern == 5u;
    bool bronze = pattern == 6u, silver = pattern == 7u;
    bool apartment = (style.x & 0x01000000u) != 0u;
    vec3 paint = decodeColor(style.x);
    uint key = style.y;
    float atten = streetSky(n, max(.0, metres.y), distanceM);
    float canopy = .72 + .28 * smoothstep(.0, 104., metres.y);
    float skyView = atten * canopy;
    float angle = max(.17, abs(dot(ray,n)));
    float nearM = 1. - smoothstep(.13,.83,texel);
    float fine = 1. - smoothstep(.35,1.94,texel);
    float middle = 1. - smoothstep(1.27,4.2,texel);
    vec2 bay = brick ? vec2(2.47,3.18) : piers ? vec2(2.16,3.72) :
               square ? vec2(4.72,4.72) : ribbon ? vec2(1.69,3.99) :
               silver ? vec2(1.52,3.96) : bronze ? vec2(1.56,4.24) : vec2(1.56,4.03);
    vec2 openings = brick ? vec2(.275,.324) : piers ? vec2(.304,.347) :
                    square ? vec2(.357,.357) : ribbon ? vec2(.436,.336) :
                    silver ? vec2(.48,.432) : vec2(.464,.385);
    vec2 coord = metres / bay;
    vec2 cell = floor(coord);
    vec2 q = fract(coord)-.5;
    vec2 aa = clamp(.57*texel/bay,.008,.45);
    float visible = box(q, openings, aa);
    float surround = box(q, openings+.039, aa);
    if (!flush && nearM>.001) {
        vec2 along = vec2(dot(ray,vec3(-n.z,0.,n.x)),ray.y);
        vec2 offset = along * ((square ? .41 : .184) / angle) / bay;
        visible = mix(visible,min(visible,box(q+offset,openings,aa)),nearM);
    }
    float trim = clamp(surround-visible,.0,1.) * fine;
    float seam = band(.5-abs(q.x), flush ? .022 : .034, aa.x) +
                 band(.5-abs(q.y), .016, aa.y);
    float mullion = band(q.x,.014,aa.x)*(brick || piers || square ? .0 : .65);
    float sill = band(q.y+.29, .011, aa.y);
    float upright = band(abs(fract(coord.x*.25)-.5)-.5, .028, .25*aa.x);
    float floorID = float(key%1021u);
    float storey = hash12(vec2(cell.y,floorID));
    float suite = hash12(vec2(floor(cell.x*.25),cell.y)+floorID);
    float paneID = hash12(cell + vec2(floorID,.675*floorID));
    float roller = smoothstep(.39,.74,suite+.12*paneID);
    float blind = smoothstep(.32-.68*roller,.39-.68*roller,q.y)*fine;
    // Farther away the narrow uprights collapse first. Integrate a
    // periodic strip over the projected pixel height, then fade to the
    // mean pane area as the floor spacing falls below two pixels.
    float dy = max(.002,texel*angle/bay.y);
    vec2 bounds = coord.y + dy*vec2(-.5,.5);
    vec2 area = floor(bounds)*(2.*openings.y)
                + clamp(fract(bounds)-.5+openings.y,0.,2.*openings.y);
    float strip = clamp((area.y-area.x)/dy,0.,1.);
    strip = mix(strip,2.*openings.y,smoothstep(.36,.74,dy));
    float pane = mix(2.*openings.x*strip,visible,fine);
    pane *= 1. - min(.91,(mullion+.35*sill)*nearM);
    float reveal = 1. - .37*trim - .20*seam*fine;
    float reflectance = silver ? .425 : bronze ? .348 : flush ? .314 : ribbon ? .224 : .135;
    vec3 tint = (flush || ribbon) ? (.30*paint + vec3(.014,.027,.042)) :
                              mix(vec3(.013,.024,.037),vec3(.047,.043,.036),suite);
    if (square) {
        reflectance=.31;
        tint=mix(vec3(.039,.058,.077),vec3(.089,.104,.113),suite);
    }
    if (ribbon) {
        // Aluminium spandrels and dark brick on fully glazed bands
        // share the same blue-green glass.
        tint = vec3(.035,.064,.076);
    }
    vec3 wall = paint;
    if (flush) {
        // Recessed dark spandrels contribute some of the same sky colour as
        // the panes and continue through the heavily foreshortened faces.
        wall *= (.56 + .13*suite)*reveal;
        if (bronze)
            wall = mix(wall,vec3(.158,.111,.072),upright*middle*.72);
        if (silver)
            wall = mix(wall,vec3(.294,.333,.358),seam*nearM*.19);
        if (louvers) {
            float slot = band(fract(metres.y*2.3)-.5,.123,min(.47,texel));
            pane = 0.;
            wall *= .63 + (slot-.246)*nearM;
        }
        roughness = .40;
    } else {
        wall *= reveal;
        if (ribbon)
            wall *= .91 + .15*storey;
        if (piers)
            wall *= .78 + .19*upright*middle + .08*fine*band(q.y+.43,.036,aa.y);
        if (nearM > .0)
            wall = wallScan(wall,brick ? brickWall : stoneWall,metres,
                            vec2(.1,.26),texel,n,frame.sun.xyz,pane,roughness,direct);
        wall = mix(wall,vec3(.064,.072,.079),trim*.61);
    }
    vec3 inside = vec3(.123,.129,.136)*blind;
    if (texel < .37 && pane>.04)
        inside += room(clamp(.5+.5*q/openings,.0,1.),ray,n,paneID,texel) *
                  (.117*(1.-blind)*(1.-smoothstep(.077,.37,texel)));
    vec2 ripple = (q*q*q*.049 + vec2(paneID-.5,storey-.5)*.007)*fine;
    float amount = mix(.90,.71+.28*paneID+.13*suite,fine);
    amount *= (.83+.17*skyView)*(.85+.21*storey) * .905;
    amount *= 1.-.19*blind;
    vec3 glow = vec3(0.);
    if (night>.0 && pane>.001) {
        glow = interior(cell,key,apartment,flush||ribbon,false,pane,smoothstep(1.3,4.77,texel));
        glow *= night * (1.-.41*blind);
    }
    return LandmarkSkin(wall,tint,inside,glow,pane,reflectance,amount,skyView,ripple);
}
#endif
