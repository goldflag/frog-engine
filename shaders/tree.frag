#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"
#include "light.glsl"
#include "leaves.glsl"
#include "canopy.glsl"

layout(location = 0) in vec3 point;
layout(location = 3) flat in vec3 right;
layout(location = 4) in vec3 local;
layout(location = 8) flat in vec3 along;
layout(location = 10) flat in vec4 envelope;
layout(location = 0) out vec4 color;

// The two CC0 scans in tile 13 retain physical grain scale on the
// stem and down each fork. RG gives the tangent normal, B diffuse
// luminance relative to its mean, A the warm-to-lichen colour shift.
vec3 barkScan(bool pine, vec2 gradients, inout vec3 normal) {
    float pitch = pine ? 2. : 1.;
    float lod = clamp(.5 * log2(max(1., max(gradients.x, gradients.y) / (pitch * pitch))), 0., 5.);
    vec2 pad = .51 * exp2(ceil(lod)) / vec2(256., 512.);
    // Stagger vertical repeats to prevent a column of identical knots.
    vec2 grain = detailUV / pitch;
    float row = floor(grain.y);
    grain.x += .381966 * row;
    vec2 at = clamp(fract(grain), pad, 1. - pad);
    float start = pine ? 1.5 : 1.;
    vec4 scan = textureLod(foliageAtlas, foliageAddress(vec2(start + .5 * at.x, 3. + at.y) * .25), lod);
    if (at.y > .84) {
        float next = clamp(fract(grain.x + .381966), pad.x, 1. - pad.x);
        vec2 address = vec2(start + .5 * next, 3. + at.y);
        vec4 upper = textureLod(foliageAtlas, foliageAddress(address * .25), lod);
        scan = mix(scan, upper, smoothstep(.84, 1., at.y));
    }
    vec3 tangent = normalize(cross(along, normal));
    tangent *= sign(dot(tangent, right));
    vec3 bitangent = normalize(along - dot(along, normal) * normal);
    vec2 slope = (scan.rg - .5) * 2.9;
    normal = normalize(normal + tangent * slope.x + bitangent * slope.y);
    return (.26 + 1.68 * scan.b) * (1. + vec3(.71, -.29, -.53) * (scan.a - .5));
}

void main() {
    uint traits = tile.y;
    bool pine = (traits & 256u) != 0u;
    float seed = float((traits >> 17) & 255u) / 255.;
    float vigor = float(traits & 255u) / 255.;
    vec3 rel = relativePoint(point);
    float dist = length(rel);
    bool isBark = tile.x == 16u || tile.x == 18u;
    float near = isBark ? 1. : smoothstep(.19, .79, dist);
    vec2 dx = dFdx(detailUV) * vec2(256., 512.);
    vec2 dy = dFdy(detailUV) * vec2(256., 512.);
    vec4 bud = foliage(fade * near);
    vec3 ray = rel / max(.0001, dist);

    // Crown curvature, then the normal of each leaf cluster or ridge of bark.
    vec2 tilt = bud.rg * 2. - 1.;
    vec3 shape = vec3(local.x, (local.y - envelope.x) * envelope.y, local.z);
    bool frond = tile.x >= 17u;
    if (tile.x < 12u) {
        // The far texture projects the whole crown onto one plane.
        // Restore its convex front for shading, including a plan view.
        vec3 v = normalize(ray * vec3(1., envelope.z * envelope.y, 1.));
        vec3 disk = shape - dot(shape,v)*v;
        float forward = sqrt(max(0.,1. - dot(disk,disk)));
        shape = disk - v * forward * (.47 + .45 * bud.b);
    }
    vec3 axis = along;
    if (tile.x == 19u || tile.x == 20u)
        axis = normalize(vec3(right.z * detailUV.x, detailUV.y, -right.x * detailUV.x));
    vec3 detail = right * tilt.x + axis * tilt.y;
    if (tile.x < 12u && cap.z > 0.) {
        // Undo the per-tree orientation of the top-down texture.
        vec2 axis = vec2(cos(envelope.w), sin(envelope.w));
        tilt = tilt.x * axis + tilt.y * vec2(-axis.y, axis.x);
        detail = mix(detail, vec3(tilt.x, 0., tilt.y), cap.z);
    }
    float wood = 1. - smoothstep(.134, .218, bud.b);
    float tropical = (1. - smoothstep(.39, .56, abs(frame.globe.y))) * (frond || pine ? 0. : 1.);
    // Adjacent crowns share a canopy in low tropical woodland. Follow
    // the orientation of individual sprays more than a single dome.
    vec3 crown = shape * (.66 - .21 * tropical) + vec3(0., .24 + .047 * tropical, 0.);
    vec3 n = normalize(detail * (1.21 + .15 * tropical) + (1. - wood) * crown - ray * .39);
    vec3 textureLight = vec3(1.);
    if (isBark) {
        n = normalize(cap);
        textureLight = barkScan(pine, vec2(dot(dx, dx), dot(dy, dy)), n);
    }
    if (tile.x == 18u) {
        // Retained diamond-shaped petiole bases on a date palm and
        // finer, nearly horizontal annular scars on fan palms.
        bool date = (traits >> 30u) == 2u;
        float pitch = date ? .142 : .074;
        float phase = detailUV.y / pitch;
        float waves = sin(6.283185 * detailUV.x + .73 * phase);
        phase += .085 * waves;
        // Petiole bases follow a shallow helix with irregular old scars.
        vec2 row = vec2(5. * detailUV.x + .314 * phase, phase - detailUV.x);
        row += vec2(.116, .099) * sin(row.yx * 2.12 + waves);
        row = fract(row + .5) - .5;
        float relief = date ? abs(row.x) + abs(row.y) : abs(row.y) * 1.3;
        float sharp = 1. - smoothstep(.14, .83, max(length(dx), length(dy)) / (512. * pitch));
        float scar = 1. - smoothstep(.0, .093, abs(relief - .50));
        n = normalize(n + sharp * (.57 * row.y * along + (date ? .76 : .10) * row.x * right));
        textureLight *= 1. + sharp * (.07 + .31 * row.y - .63 * scar);
    } else if (tile.x >= 19u) {
        vec3 face = normalize(cross(right, axis));
        if (cap.z < 0.)
            face += right * cap.z * clamp(77. * (uv.x - .5), -1., 1.);
        if (dot(face, ray) > 0.)
            face = -face;
        n = normalize(.47 * n + face + detail * 1.29);
    }
    float wet = weatherRain();
    float open = smoothstep(.11, .91, local.y);
    vec3 pigment = canopyPigment(seed, vigor, bud.b, point.y, open, pine);
    float age = float((traits >> 20u) & 255u) / 255.;
    vec3 woodDye = mix(vec3(.088, .070, .053), vec3(.211, .195, .169), age);
    if (pine)
        woodDye = mix(vec3(.085, .054, .038), vec3(.148, .123, .091), age);
    if (tile.x >= 17u) {
        pigment = mix(vec3(.048, .069, .029), vec3(.099, .126, .047), .61 * vigor + .39 * seed);
        if (tile.x == 21u) {
            pigment = mix(vec3(.121, .114, .021), vec3(.344, .075, .014), cap.y);
            pigment *= .71 + .39 * cap.x + .52 * (bud.b - .5);
        } else if (tile.x >= 19u) {
            float old = smoothstep(.76, 1.13, cap.y + .34 * (cap.x - .5));
            pigment = mix(pigment, vec3(.137, .105, .038), old);
            pigment = mix(pigment, vec3(.174, .135, .064), 1. - smoothstep(.003, .017, abs(uv.x - .5)));
            if (tile.x == 20u)
                pigment = mix(pigment * vec3(.98, .83, .96), vec3(.254, .161, .077), cap.z);
            pigment *= .57 + .66 * smoothstep(.19, .95, uv.y);
        }
        woodDye = mix(vec3(.118, .094, .078), vec3(.218, .194, .158), age);
    }
    if (growthStage.w == -2.) {
        // Shedding blue gum bark exposes pale wood between bands
        // of weathered outer bark, mostly beyond the rough foot.
        vec3 pale = mix(vec3(.284, .244, .191), vec3(.42, .378, .30), age);
        woodDye = mix(woodDye, pale, smoothstep(.034, .27, local.y));
        textureLight = mix(textureLight, vec3(1.), .55 * open);
    } else if (growthStage.w == -1.) {
        // Broad pale bark and recently clipped green shoots. The young
        // foliage is more yellow where it has grown past the canopy.
        float shoot = smoothstep(.571,1.,local.y) * (.51 + .49 * vigor);
        pigment = mix(vec3(.031, .048, .009), vec3(.129, .155, .029), shoot);
        woodDye = mix(vec3(.292, .243, .191), vec3(.451, .382, .317), age);
        if (isBark)
            textureLight = mix(vec3(1.), textureLight, .46);
    }
    pigment = seasonalLeaves(pigment, bud.b, local);
    if (!isBark)
        woodDye *= .68 + .32 * growthStage.x;
    pigment = mix(pigment, woodDye, wood);
    pigment *= 1. - (.11 + wood * .14) * wet;

    // Blue separates bark from foliage and exposed tips from inner leaves.
    float leaf = .29 + 1.74 * bud.b * bud.b * (.59 + .41 * bud.b);
    if (pine)
        leaf *= 1.18;
    float bark = (.26 + 6.1 * bud.b) * mix(.46, 1., smoothstep(.0, .115, local.y));
    if (growthStage.w < 0. && isBark)
        bark = .67 + .84 * bark;
    // Overlapping broadleaf stands conceal lower sunlit branches.
    // Keep a coherent, dark floor and let the exposed tips glint.
    leaf = mix(leaf, .16 + .74 * leaf, tropical);
    float cavity = mix(leaf, bark, wood);
    pigment *= textureLight;
    // The weather profile controls settled snow. Exposed boughs retain it
    // in uneven patches. Bare trunks and the shaded core stay mostly clear.
    float snow = snowfall();
    if (snow > 0.) {
        float slope = mix(.46 + .50 * detail.y + .17 * open, .78, tile.x < 12u ? cap.z : 0.);
        float deposit = smoothstep(.34, .87, slope + .51 * (bud.b - .49));
        snow *= deposit * (1. - .78 * wood) * (pine ? 1. : .77);
        if (growthStage.x < 1.) {
            // Snow lies on the upper face of a bare branch. The
            // steep, windward ridges of a bole retain only a trace.
            float top = isBark ? smoothstep(.19, .80, cap.y * .72 + n.y * .28) : .28 * open;
            snow = mix(snow, snowfall() * top, wood * (1. - growthStage.x));
        }
        pigment = mix(pigment, vec3(.75, .81, .86), snow);
        cavity = mix(cavity, .94, snow * .68);
    }
    float visibilityToSun = visibility(point, n);
    vec2 terrainLight = reliefVisibility(rel.xz, point.y);
    // Resolve the remaining chord through each crown to the light.
    // A leaf seen against the sky can transmit sunlight on its reverse
    // face. Needles scatter less and cast a denser interior shadow.
    vec3 direction = beamDirection();
    vec3 l = normalize(direction * vec3(1., envelope.z * envelope.y, 1.));
    float cosLight = dot(shape,l);
    float crossing = max(.0, cosLight*cosLight + 1. - dot(shape,shape));
    float path = max(0.,sqrt(crossing) - cosLight);
    float exposure = smoothstep(.10,.91, dot(shape,shape));
    float needle = pine ? 1. : 0.;
    float leaves = (1. - wood) * (1. - snow);
    float density = (frond ? 1.03 : 1.24 + .45*needle) * growthStage.x;
    float column = exp2(-path * density);
    float shelter = mix(.54, 1., column);
    float facing = dot(n,direction);
    float diffuse = max(0.,facing);
    float forward = max(0.,dot(ray,direction));
    float back = max(0.,-facing) * (.41 + .82 * forward * forward);
    float transmission = leaves * (.16 + back * (1. - .53*needle));
    vec3 through = mix(vec3(.96,1.04,.81), vec3(1.,.94,.91), smoothstep(1.,1.83,-growthStage.y));
    if (tile.x == 19u)
        through = vec3(1.34, 1.32, .94);
    float reflection = max(0.,dot(reflect(ray,n),direction));
    float roughness = mix(.43, .27, wet) + .19 * wood;
    if (frond)
        roughness *= .84;
    float sheen = pow(reflection, 3.1 / (roughness * roughness));
    sheen *= (.028 + .117 * wet) * diffuse * (1. - .91 * wood) * (1. - .77 * snow);
    if (tile.x == 19u)
        sheen *= 1.93;
    float glint = mix(.144 + .027 * tropical, 1., visibilityToSun);
    vec3 light = beamLight(.001 * point.y) * (sunTransmission(rel) * terrainLight.x);
    vec3 sun = light * glint * shelter * (1. - .10 * tropical);
    vec3 sky = surfaceSky(point.y,rel.xz) * terrainLight.y * vec3(2.09, 1.87, 1.44) * (.89 + .11 * n.y);
    sky *= (1. - .28 * (1. - exposure) * growthStage.x) * (1. + .54 * tropical);
    // Diffuse light bounced from neighbouring foliage reaches the
    // lower surface even under a closed crown.
    vec3 fill = vec3(.083, .081, .044) * max(.0, direction.y) * growthStage.x * (1. - .64*wood);
    vec3 direct = diffuse * 1.12 + .057 + transmission * through;
    vec3 result = (pigment * (sky + light * fill + sun * direct) + sun * sheen) * cavity * mix(.78,1.06,open);
    color = displayColor(aerialPerspective(result, ray, .001 * dist, .001 * point.y, 1.));
}
