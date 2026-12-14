#ifndef FROG_STRAND
#define FROG_STRAND
#include "shoreline.glsl"
#include "materials.glsl"

// The sand and water shaders share the same moving, irregular wet edge.
// Positive is underwater. The thin advancing tongue rounds into fingers
// as it crosses shore-parallel variations in the slope.
float wetEdge(vec2 p, vec3 shore) {
    float time = frame.wind.w;
    vec2 motion = vec2(.12, .034) * time;
    vec3 bend = lattice(p * vec2(.149,.286) - motion);
    vec3 tip = lattice(p * vec2(.411,1.324) - motion.yx - .24*bend.zy);
    return shore.x + swash(p) + 1.15*bend.x + .29*tip.x + .085*lattice(3.14*p).x;
}

// Washed sand is smoother, cooler and darker. Ripples, pale fragments
// and fine grit remain fixed in place under the draining film.
void strandSurface(inout vec3 sand, inout vec3 n, vec2 p, float film,
                   float pixel, float exposure, float noise, float grain) {
    vec3 drift = lattice(p * vec2(.65,.17));
    float flecks = lattice(p * 29.).x * (1. - smoothstep(.011,.086,pixel));
    vec3 tint = mix(vec3(.342,.290,.213), vec3(.097,.080,.063), film);
    tint *= 1. + .21*noise + .18*grain + .25*drift.x + .46*flecks;
    float sharp = 1. - smoothstep(.058,.45,pixel);
    if (sharp > .0 && hasDetailScans()) {
        mat2 turn = mat2(.8,.6,-.6,.8);
        vec2 st = p + .13 * drift.yz;
        SurfaceScan fine = detailScan(sandScan,st/2.1,pixel/2.1);
        SurfaceScan coarse = detailScan(shingleScan,turn * st/2.5,pixel/2.5);
        float gravel = smoothstep(.015,.44,drift.x+.4*noise+.15*grain) * (1.-.72*film);
        vec3 pigment = mix(fine.color,coarse.color,gravel);
        vec2 slope = mix(fine.slope,transpose(turn)*coarse.slope,gravel);
        n = normalize(n+vec3(slope.x,0.,-slope.y)*(exposure*sharp*(.83-.77*film)));
        tint *= mix(vec3(1.),pigment,.94*sharp);
    }
    // Damp ridges parallel to the receding waterline.
    float ripple = dot(p,vec2(17.2,1.1)) + 9.*drift.x + 6.*noise + 1.84*grain;
    float ridges = sharp * smoothstep(-.29,.21,noise) * (.29+.71*film);
    tint *= 1. + ridges * (.048*sin(ripple)+.036*sin(2.12*ripple));
    n = normalize(n+vec3(.036,0.,.0024)*cos(ripple)*ridges*exposure);
    sand = mix(sand,tint,.97*exposure);
}

// World-space foam. A mass of small entrained bubbles clots into
// contiguous patches. The films split into individual cells in the wake.
// Use the advection distance as a coordinate, independent of camera FPS.
vec3 beachFoam(vec2 p, vec3 shore, vec2 grad, Breaker surf, float sand, float pixel) {
    float t = frame.wind.w;
    float edge = wetEdge(p,shore);
    float bore = smoothstep(.13,.68,surf.cap);
    float front = sand * (1. - smoothstep(0.,12.,shore.x));
    float retreat = sin(.652*t+.006*p.y);
    vec2 stream = p + vec2(-.61,.146)*t + grad*retreat;
    // Oblique planes through the periodic volume have no short period.
    // Transport each band with the larger eddies as the bore disperses.
    const mat2x3 field = mat2x3(vec3(.898,-.394,.198),vec3(.393,.52,-.757));
    vec3 flow = field * stream;
    vec4 eddy = vapor(.018*flow + vec3(.0,.0,.017*t));
    vec3 stretch = flow+2.28*(eddy.rag-.5);
    float boil = dot(eddy.rag-vec3(.5),vec3(.73,.44,.29));
    vec4 cells = vapor(vec3(.165,.116,.133)*stretch + vec3(.0,.021*t,.0));
    vec3 swirl = stretch + .37*(cells.rag-.5);
    float tear = dot(cells.rab-.5,vec3(.58,.46,.53));
    float lace = .33;
    float froth = .0;
    if (pixel < .68) {
        vec4 bubbles = vapor(vec3(.72,.51,.47)*swirl+vec3(.061*t,.0,.0));
        float detail = 1.-smoothstep(.056,.68,pixel);
        froth = dot(bubbles.rab-.5,vec3(.84,.36,.62))*detail;
        float veins = abs(bubbles.g*.64+bubbles.r*.36-.46);
        lace = mix(lace,1.-smoothstep(.007,.063+pixel*.14,veins),detail);
        if (pixel < .105) {
            vec4 pores = vapor(2.6*(swirl+.094*bubbles.rag)+vec3(.0,.0,.09*t));
            float d = 1.-smoothstep(.023,.105,pixel);
            froth += .84*d*(pores.r-.49);
            lace *= 1.+d*(pores.a-.5);
        }
    }
    float age = smoothstep(.025,.46,surf.cap+surf.wash);
    float remnant = .087 + .17*smoothstep(-.38,.37,boil);
    float band = smoothstep(-.1,.2,edge) * (1.-smoothstep(.095,.44+pixel,abs(edge-.19+.31*tear)));
    float head = surf.cap*(1.-.84*front) + surf.wash + front*(remnant+.35*band);
    float weight = clamp(.81*surf.cap+.76*surf.wash+.46*front,.0,1.);
    float clump = .53*boil+.74*tear+.79*froth;
    float density = .81*head + clump;
    float film = smoothstep(.28,.73,density);
    float mass = .71*film + .39*lace*smoothstep(.079,.45,density+.086);
    mass += .092*head + .071*age + .12*band*front;
    mass *= smoothstep(.008,.173,weight);
    float bubbles = clamp(mass*(.89+.39*froth+.19*tear+.14*boil),0.,.953);
    float plume = (1.-.86*front)*(head+.40*age)*(.95+.54*boil+.49*tear);
    float push = (bore+.64*age)*(.09*tear+.16*froth) + front*(.034*tear+.077*froth);
    return vec3(bubbles,plume,push);
}
#endif
