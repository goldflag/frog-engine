#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "light.glsl"
#include "street_lights.glsl"

layout(location = 0) in vec3 origin;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 surface;
layout(location = 3) flat in uvec3 style;
layout(location = 4) in vec2 coverage;
layout(location = 0) out vec4 color;

float ellipse(vec2 p, vec2 size, float texel) {
    float r = length(p / size), aa = min(1., texel / min(size.x,size.y));
    return 1.-smoothstep(.72-aa,1.1+aa,r);
}

// Paint features in the undeformed head, so eyes follow a glance and
// nothing swims over a face when the camera moves. Sizes are in metres.
vec3 features(vec3 skin, vec3 p, float texel, float seed, uint flags) {
    float front = 1.-smoothstep(-.088,-.06,p.z);
    if (front == 0.) return skin;
    vec2 eye = vec2(abs(p.x)-.030-.004*seed,p.y-1.622);
    vec3 c = skin * (1.-.26*ellipse(eye,vec2(.026,.016),texel));
    c *= 1.-.23*ellipse(vec2(p.x,p.y-1.577),vec2(.017,.007),texel);
    float cheek = ellipse(vec2(abs(p.x)-.048,p.y-1.592),vec2(.03,.019),texel);
    c *= vec3(1.) + cheek * vec3(.082,-.053,-.017);
    float corner = .0027*smoothstep(.002,.021,abs(p.x));
    vec2 mouth = vec2(p.x,p.y-1.552-corner-.0014*cos(380.*p.x));
    float lip = ellipse(mouth,vec2(.024,.0057),texel);
    c *= 1.-.18*ellipse(vec2(p.x,p.y-1.539),vec2(.018,.004),texel);
    c = mix(c,c*vec3(.86,.47,.51),lip);
    c *= 1.-.47*ellipse(mouth-vec2(0.,.001),vec2(.023,.0017),texel);
    if (texel < .01) {
        float detail = 1.-smoothstep(.004,.010,texel);
        float white = ellipse(eye,vec2(.014,.0058),texel);
        float iris = ellipse(eye,vec2(.0052),texel);
        c = mix(c,vec3(.51,.46,.43),.76*white*detail);
        c = mix(c,vec3(.026,.023,.018),.92*iris*detail);
        c += .21*detail*ellipse(eye-vec2(.001,.001),vec2(.0015),texel);
    }
    c *= 1.-.59*ellipse(eye-vec2(0.,.004),vec2(.015,.0024),texel);
    vec2 brow = eye-vec2(0.,.018-.004*abs(eye.x*54.-.13));
    c *= 1.-.62*ellipse(brow,vec2(.022,.0035),texel);
    if ((flags & 32u) != 0u) {
        // Darkened metal eyeglass rims and restrained sky reflection.
        float lens = ellipse(eye, vec2(.027,.018),texel);
        float rim = max(0.,lens-ellipse(eye,vec2(.023,.014),texel));
        c = c * (1.-.85*rim) + vec3(.014,.019,.025)*lens;
    } else if (seed > .63 && (flags & 64u) == 0u) {
        float jaw = 1.-smoothstep(1.536,1.554+.52*abs(p.x),p.y);
        float beard = max(jaw,ellipse(vec2(p.x,p.y-1.563),vec2(.022,.006),texel));
        c *= 1.-.65*beard;
    }
    return mix(skin,c,front);
}

void main() {
    // The eight temporal samples cover the same pixel with different
    // thresholds. This also smooths the fade at the edge of a full crowd.
    float threshold = fract(52.982 * fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))) +
                            .375 * frame.sampleInfo.w);
    if (coverage.x <= threshold) discard;
    uint kind = style.y, flags = style.z & 255u;
    float seed = float((style.z>>8) & 255u) / 255.;
    vec3 p = surface.xyz;
    vec3 delta = relativePoint(origin);
    float dist = max(.01,length(delta));
    float texel = dist * 2. * frame.upTan.w / frame.viewport.y;
    vec3 ray = delta / dist, n = normalize(normal);
    vec3 sun = beamDirection();
    vec3 srgb = vec3(style.x>>16,(style.x>>8)&255u,style.x&255u) * (1./255.);
    vec3 paint = srgb * (srgb * (srgb*.305306011 + .682171111) + .012522878);
    float wet = weatherRain();
    float day = smoothstep(-.1,.24,frame.sun.y);
    float gloss = .013, power = 27., forward = .0;
    float incidence = abs(dot(n,ray));
    float edge = pow(max(0.,1.-incidence),3.);
    vec3 emission = vec3(0.);
    float tint = (.93+.13*seed)*surface.w;
    float ao = mix(.55,1.,smoothstep(.04,.84,p.y));
    float fine = 1.-smoothstep(.008,.031,texel);
    if (kind == 1u || kind == 2u) {
        forward = .21;
        if (kind == 1u && texel < .023) paint = features(paint,p,texel,seed,flags);
        if (kind == 2u && p.z < -.119 && p.y > 1.57)
            tint *= 1.-.65*ellipse(vec2(abs(p.x)-.009,p.y-1.576),vec2(.005,.0028),texel);
        paint *= vec3(1.09,1.,.965);
        gloss = .024;
    } else if (kind == 3u) {
        // Streaks curve around the sides of the head; avoid subpixel hair.
        if (texel < .014) {
            float turn = p.x + p.z*.74 + (p.y-1.49)*(p.y-1.49)*1.36;
            vec3 locks = lattice(vec2(turn*154.,p.y*18.));
            float level = 1.-smoothstep(.002,.014,texel);
            tint *= 1.+.57*locks.x*level;
            n = normalize(n + vec3(.141,.0,-.14)*locks.y*level);
        }
        tint *= .71 + .31*smoothstep(1.53,1.71,p.y);
        gloss = .056;
        power = 37.;
    } else if (kind == 4u || kind == 5u) {
        gloss = kind == 4u ? .079 : .32;
        power = kind == 4u ? 45. : 75.;
    } else if (kind == 6u) {
        // Rain cover is double-sided. Screen-door transmission lets
        // clear vinyl reveal the actual carrier and steel ribs.
        bool vinyl = (flags & 4u) != 0u;
        if (vinyl) {
            if (temporalScene && threshold > .60+.34*edge) discard;
            tint *= temporalScene ? .85 : .64;
        }
        if (dot(n,ray) > 0.) {
            n = -n;
            tint *= vinyl ? .78 : .55;
        }
        tint *= 1.-.44*smoothstep(.964,1.,coverage.y);
        gloss = (vinyl ? .28 : .15) + .28 * edge;
        power = 67.;
        forward = vinyl ? .51 : .115;
        ao = 1.;
    } else if (kind == 9u) {
        emission = vec3(.10,.16,.23);
        paint *= .21;
    } else {
        if (dot(ray,n) > 0.) n = -n;
        if (fine > 0.) {
            // Broad irregular creasing near articulated joints and a
            // weave which vanishes below its projected sample rate.
            float seam = kind == 8u ? .501 : 1.105;
            float fold = exp(-abs(p.y-seam)*13.);
            vec3 broad = lattice(vec2(p.x+.32*p.z,p.y+seed)*vec2(21.,48.));
            tint *= 1. + fine * (.28+.68*fold)*broad.x;
            n = normalize(n+fine*vec3(broad.y*.051,broad.z*(.064+.19*fold),-broad.y*.03));
            // Stitching, shaded placket and transverse quilting. Coordinates
            // are stable in the cloth as the sleeve or knee bends.
            if ((style.z>>16) == 0u) {
                float placket = 1.-smoothstep(.003,.007+texel,abs(p.x));
                if (p.z<-.075 && p.y<1.39) tint *= 1.-.34*placket*fine;
                if ((flags>>6) == 0u && seed > .38) {
                    float pitch = fract((p.y+.14*p.x+seed)*14.3);
                    float curl = smoothstep(.015,.124,min(pitch,1.-pitch));
                    tint *= 1.-.24*(1.-curl)*fine;
                }
                if ((flags>>6) == 1u && p.y<1.08) {
                    float crease = cos(p.x*68.+p.y*3.);
                    tint *= 1.+.098*crease*fine;
                }
            } else if (kind == 8u) {
                float stitch = 1.-smoothstep(.001,.006+texel,abs(p.z+.003));
                tint *= 1.-.28*stitch*fine;
            }
            if (texel < .005) {
                vec2 yarn = vec2(p.x+p.z,p.y);
                float variation = lattice(yarn*vec2(365.,kind==10u?34.:332.)).x;
                tint *= 1.+.24*variation*(1.-smoothstep(.001,.005,texel));
            }
        }
        gloss = .013 + .039*wet;
        paint *= 1.-.18*wet;
    }
    if ((flags & 16u) != 0u && kind != 6u)
        ao *= 1.-.37*smoothstep(1.,1.67,p.y);
    vec3 sky = surfaceSky(origin.y,delta.xz) * vec3(1.59,1.37,1.17);
    float direct = max(.0,(dot(n,sun)+forward)/(1.+forward));
    float shadow = direct > .001 ? visibility(origin,n) : 0.;
    vec3 sunlightColor = beamLight(origin.y*.001) * sunTransmission(delta);
    vec3 ambience = (sky * (.69+.29*n.y) + vec3(.037,.031,.027)*day)*ao;
    vec3 albedo = tint * paint;
    vec3 base = albedo * (ambience+sunlightColor*direct*shadow);
    vec3 r = reflect(ray,n);
    float shine = pow(max(0.,dot(sun,r)),power);
    base += gloss * (sunlightColor * shadow * shine + sky * (.12+.31*edge));
    base += sky * (.019*edge*ao);
    if (dist < 119. && lighting.bounds.w > 0.)
        base += localLight(origin,n,ray,wet,min(.69,gloss*1.9),albedo*.68);
    color = displayColor(aerialPerspective(base+emission,ray,dist*.001,origin.y*.001, 1.));
}
