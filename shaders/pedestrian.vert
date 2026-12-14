#version 450
#extension GL_GOOGLE_include_directive : require
#include "pedestrian.glsl"

layout(location = 0) in vec3 point;
layout(location = 1) in vec3 face;
layout(location = 2) in vec2 finish;
layout(location = 3) in uvec2 paint;
layout(location = 0) out vec3 origin;
layout(location = 1) out vec3 normal;
layout(location = 2) out vec4 surface;
layout(location = 3) flat out uvec3 style;
layout(location = 4) out vec2 coverage;
layout(constant_id = 0) const bool depthPass = false;

void main() {
    uint flags = fabric.x >> 24;
    uint option = paint.x >> 8;
    bool hide = (option == 1u && (flags & 1u) == 0u) ||
                (option == 2u && (flags & 2u) == 0u) ||
                (option == 3u && (flags & 2u) != 0u) ||
                (option == 4u && (flags & 8u) == 0u) ||
                (option == 5u && (flags & 8u) != 0u);
    if (hide) {
        gl_Position = vec4(0., 0., -1., 1.);
        return;
    }

    uint joint = paint.y & 255u;
    uint swatch = paint.x & 255u;
    vec3 p = point;
    vec3 n = face;
    float lift = trunk.x - hipY;
    if (joint >= 3u && joint <= 6u) {
        bool left = joint == 3u || joint == 5u;
        vec4 leg = left ? leftLeg : rightLeg;
        float side = left ? -1. : 1.;
        p.x *= body.z;
        if (joint >= 5u) {
            vec2 toe = rotor(side * (.062 + .00028 * float(fabric.y >> 24)));
            p.xz = rotatePair(p.xz - vec2(side * .094 * body.z,0.),toe) + vec2(side * .094 * body.z,0.);
            n.xz = rotatePair(n.xz,toe);
            vec2 shoe = left ? feet.xy : feet.zw;
            p.yz = anklePosition(leg) + rotatePair(p.yz - vec2(ankleY, 0.), shoe);
            n.yz = rotatePair(n.yz, shoe);
        } else {
            // The skin is one continuous tube; blend across the knee
            // and relax the weight where the trousers meet the pelvis.
            vec2 pivot = vec2(trunk.x, 0.) - .435 * leg.xy;
            float u = smoothstep(.443, .561, point.y);
            vec2 r = mix(leg.zw, leg.xy, u);
            vec2 bent = pivot + rotatePair(point.yz - vec2(kneeY, 0.), r);
            p.yz = mix(bent, vec2(point.y + lift, point.z), smoothstep(.819, .976, point.y));
            n.yz = rotatePair(n.yz, r);
            // Tuck the covered thigh under the coat. The loose hem
            // follows the two legs below; never intersect the outer shell.
            bool trench = (flags >> 6) == 1u;
            float inside = trench ? smoothstep(.612,.798,p.y-lift) : smoothstep(.79,.966,p.y-lift);
            p.xz *= 1. - inside * vec2(.20,.56);
            p.x += trunk.y * smoothstep(.082, hipY, point.y);
        }
        p.y += side * .094 * body.z * slope().y * (1. - smoothstep(.1, hipY, point.y));
    } else if (joint == 2u) {
        p.xz *= body.zw * vec2(.96,.89);
        p.xy += vec2(trunk.y, lift);
    } else {
        if (joint == 1u) {
            // Look relative to the shoulders, then tip around the neck.
            float character = float(fabric.y >> 24) / 255.;
            p.x *= .928 + .124 * character;
            if ((paint.y >> 8) == 3u && (flags >> 6) == 1u)
                p.y -= (.41 * character - .18) * max(.0,1.612-p.y);
            vec2 nod = rotor(-motion.x);
            vec2 gaze = rotor(trunk.w);
            if ((flags & 8u) != 0u && (flags & 16u) == 0u && (paint.y >> 8) == 3u &&
                (flags >> 6 == 0u || flags >> 6 == 3u)) {
                // Fold the crown and bun underneath the knit cap.
                p.xz *= 1. - .36*smoothstep(1.609,1.665,p.y);
                p.y -= .037*smoothstep(1.624,1.717,p.y);
            }
            p.yz -= vec2(1.506, -.014);
            p.yz = rotatePair(p.yz, nod);
            p.xz = rotatePair(p.xz, gaze);
            p.yz += vec2(1.506, -.014);
            n.yz = rotatePair(n.yz, nod);
            n.xz = rotatePair(n.xz, gaze);
        } else if (joint == 0u) {
            p.xz *= body.zw;
            if (point.y < .95) {
                // Pull the skirt forward over the advancing thigh and
                // back over the trailing one, with a soft fold between.
                float leg = mix(leftLeg.y, rightLeg.y, smoothstep(-.15,.15,point.x));
                float front = max(0.,max(leftLeg.y,rightLeg.y));
                float back = min(0.,min(leftLeg.y,rightLeg.y));
                float pull = mix(front,back,smoothstep(-.11,.11,point.z));
                float hem = max(.0,.95-point.y);
                p.z += hem * (.042*motion.z - mix(pull,leg,.51));
                p.y += hem * abs(leg) * .127;
            }
        } else {
            bool left = joint == 7u || joint == 9u;
            bool gripping = !left && (flags & 18u) != 0u;
            vec4 arm = left ? leftArm : rightArm;
            vec2 elbow = vec2(1.415,0.) - .31 * arm.xy;
            if (joint == 7u || joint == 8u) {
                float u = smoothstep(1.047, 1.167, point.y);
                vec2 r = mix(arm.zw, arm.xy, u);
                vec2 bent = elbow + rotatePair(p.yz - vec2(1.105,0.), r);
                p.yz = mix(bent, p.yz, smoothstep(1.329, 1.444, p.y));
                n.yz = rotatePair(n.yz, r);
                if (gripping) p.x -= .067 * (1.-u) * (1.-smoothstep(.78,1.14,point.y));
                p.x *= body.z;
            } else {
                vec2 grip = elbow - .332 * arm.zw;
                p.yz += grip - vec2(.773, 0.);
                p.x += (left ? -.272 : .185) * body.z - (left ? -.272 : .25);
            }
        }
        float twist = trunk.z * smoothstep(.91,1.415,joint >= 7u ? 1.415 : point.y);
        vec2 spine = rotor(-motion.y), turn = rotor(twist);
        p.yz = rotatePair(p.yz - vec2(hipY,0.), spine) + vec2(trunk.x,0.);
        p.xz = rotatePair(p.xz,turn);
        p.x += trunk.y;
        n.yz = rotatePair(n.yz,spine);
        n.xz = rotatePair(n.xz,turn);
    }
    origin = toChart(p);
    normal = n;
    normal.xz = rotatePair(n.xz, body.xy);
    uint color = swatch < 4u ? fabric[swatch] : swatch < 8u ? detail[swatch-4u]
               : swatch == 8u ? 0x211f21u : swatch == 9u ? 0x9da0a2u : 0xe3ded4u;
    style = uvec3(color & 0xffffffu, paint.y >> 8, flags | ((fabric.y >> 24) << 8) | (swatch << 16));
    surface = vec4(point,finish.x);
    coverage = vec2(motion.w,finish.y);
    gl_Position = depthPass ? shadowPosition(origin) : projectObject(origin);
}
