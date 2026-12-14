#version 450
#extension GL_GOOGLE_include_directive : require
#include "atmosphere.glsl"

layout(location = 0) in vec3 worldPosition;
layout(location = 1) in float lodLevel;
layout(set = 0, binding = 1) uniform sampler2D heights;
layout(set = 0, binding = 2) uniform sampler2D satellite;
layout(set = 0, binding = 4) uniform sampler2D detailHeight;
layout(set = 0, binding = 5) uniform sampler2D detailPhoto;
layout(location = 0) out vec4 color;

float heightAt(sampler2D dem, vec2 uv, float lod) {
    return textureLod(dem, uv, lod).r * 65535.0;
}

// Match the vertex transition. 0 in eye.w means only the base chart is present.
float detailWeight(vec2 p) {
    if (frame.eye.w <= 0.0) return 0.0;
    float edge = max(abs(p.x), abs(p.y));
    return (1.0 - smoothstep(9900.0, 12000.0, edge))
         * (1.0 - smoothstep(9000.0, 20000.0, length(p - frame.eye.xz)));
}

// Take derivatives at each source's own scale before blending. A transition
// between satellite passes cannot introduce a false cliff in the lighting.
const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
struct Maps {
    float height;
    vec2 gradient;
    float convexity;
    float ridge;
    vec3 photo;
    float low;
};

Maps readMaps(sampler2D dem, sampler2D photo, float extent, vec2 dx, vec2 dy, float footprint) {
    vec2 uv = worldPosition.xz / extent + 0.5;
    float cell = extent / frame.world.z;
    float lod = max(0.0, log2(max(footprint / cell, 1e-4)) - 0.35);
    float stepM = cell * exp2(lod) * 0.65;
    vec2 offset = vec2(stepM / extent, 0.0);
    float w = heightAt(dem, uv - offset, lod);
    float e = heightAt(dem, uv + offset, lod);
    float n = heightAt(dem, uv - offset.yx, lod);
    float s = heightAt(dem, uv + offset.yx, lod);
    Maps data;
    data.height = heightAt(dem, uv, lod);
    data.gradient = vec2(e - w, s - n) / (2.0 * stepM);
    data.convexity = (data.height - (w + e + n + s) * 0.25) / stepM;
    data.ridge = (data.height - heightAt(dem, uv, lod + 2.45)) / (8.0 * stepM);
    data.photo = textureGrad(photo, uv, dx / extent, dy / extent).rgb;
    data.low = dot(textureLod(photo, uv, lod + 2.0).rgb, luma);
    return data;
}

Maps sampleTerrain(vec2 dx, vec2 dy, float footprint, float fine) {
    if (fine <= 0.0) return readMaps(heights, satellite, frame.world.x, dx, dy, footprint);
    Maps inner = readMaps(detailHeight, detailPhoto, frame.eye.w, dx, dy, footprint);
    if (fine >= 1.0) return inner;
    Maps data = readMaps(heights, satellite, frame.world.x, dx, dy, footprint);
    data.height = mix(data.height, inner.height, fine);
    data.gradient = mix(data.gradient, inner.gradient, fine);
    data.convexity = mix(data.convexity, inner.convexity, fine);
    data.ridge = mix(data.ridge, inner.ridge, fine);
    data.photo = mix(data.photo, inner.photo, fine);
    data.low = mix(data.low, inner.low, fine);
    return data;
}

// Progressively wider DEM samples give crags and valley walls a soft cast
// shadow. The first three samples cover nearby Swiss relief if available.
// The long ray always continues onto the regional map beyond the inner tile.
float sunlightVisibility(float h, float fine, float footprint) {
    vec3 sun = frame.sun.xyz;
    float horizontal = max(length(sun.xz), 1e-3);
    vec2 direction = sun.xz / horizontal;
    float gradient = sun.y / horizontal;
    float occlusion = 0.0;
    float cell = frame.world.x / frame.world.z;
    float r = max(cell, footprint) * 1.8;
    if (fine > 0.0 && footprint < 40.0) {
        for (int i = 0; i < 3; ++i) {
            float nearM = 9.0 * float(1 << i);
            vec2 p = worldPosition.xz + nearM * direction;
            float top = heightAt(detailHeight, p / frame.eye.w + 0.5, 0.0);
            float block = smoothstep(0.4, 4.5, top - h - nearM * gradient);
            occlusion = max(occlusion, block * fine * (1.0 - smoothstep(9.0, 40.0, footprint)));
        }
    }
    for (int i = 0; i < 9; ++i) {
        float mip = max(0.0, log2(r / (cell * 8.0)));
        vec2 p = worldPosition.xz + r * direction;
        float top = heightAt(heights, p / frame.world.x + 0.5, mip);
        if (fine > 0.0 && r < 500.0) {
            float nearMip = max(0.0, log2(r / 48.0));
            float local = heightAt(detailHeight, p / frame.eye.w + 0.5, nearMip);
            top = mix(top, local, detailWeight(p) * (1.0 - smoothstep(150.0, 500.0, r)));
        }
        float rise = top - h - r * (gradient + r * frame.world.y * 0.5);
        float blur = cell * 0.32 + r * 0.026;
        float weight = 1.0 - smoothstep(6000.0, 16000.0, r);
        occlusion = max(occlusion, weight * smoothstep(0.0, 2.0 * blur, rise));
        r *= 1.96;
    }
    return 1.0 - occlusion;
}

vec3 surfaceRadiance(Maps data, float footprint, float fineWeight, vec3 ray) {
    float h = data.height;
    vec2 gradient = data.gradient;
    vec3 normal = normalize(vec3(-gradient.x, 1.0, -gradient.y));
    vec3 photo = data.photo;
    // Reduce the photograph's baked contrast while preserving moraine detail.
    float lum = dot(photo, luma);
    float low = data.low;
    float detail = (lum - low) / (0.024 + lum + low);
    float cliff = 1.0 - smoothstep(0.45, 0.82, normal.y);
    float lake = (1.0 - smoothstep(0.003, 0.033, length(gradient)))
               * smoothstep(0.012, 0.037, photo.b - photo.r)
               * (1.0 - smoothstep(0.10, 0.24, lum));
    float snow = smoothstep(0.32, 0.80, lum);
    float frozen = smoothstep(2700.0, 3650.0, h) * smoothstep(0.59, 0.91, normal.y);
    snow = max(snow, frozen * smoothstep(0.08, 0.52, lum));
    vec3 rock = vec3(0.195, 0.174, 0.153);
    vec3 base = 0.50 * photo + 0.38 * sqrt(photo);
    base += mix(vec3(0.011, 0.013, 0.006), 0.18 * rock, smoothstep(1700.0, 2500.0, h));
    base = mix(base, rock, cliff * 0.29);
    base = mix(base, vec3(0.84, 0.88, 0.91), snow * 0.52);
    base *= 1.0 + detail * (0.62 - 0.3 * snow);
    if (frame.world.w == 2.0) {
        lake = 0.0;
        snow = frozen;
        base = mix(vec3(0.095, 0.15, 0.068), rock, max(cliff, smoothstep(1800.0, 2400.0, h)));
        base = mix(base, vec3(0.82, 0.86, 0.90), snow);
    }

    if (footprint < 60.0) {
        // Analytic slopes preserve the direction of the lighting on fine
        // fractures. Near-vertical faces show their bedding in elevation.
        const mat2 turn = mat2(0.8, -0.6, 0.6, 0.8);
        vec2 p = worldPosition.xz;
        vec2 strata = vec2(dot(p, vec2(0.91, -0.42)), h + dot(p, vec2(0.13, -0.17)));
        vec3 broad = lattice(turn * p / 24.0) * (1.0 - smoothstep(9.0, 32.0, footprint));
        vec3 bands = lattice(strata / vec2(55.0, 24.0) + 0.7 * broad.x) * cliff
                   * (1.0 - smoothstep(15.0, 60.0, footprint));
        vec3 fine = lattice((p + h * vec2(-0.31, 0.21)) / 7.0) * (1.0 - smoothstep(2.0, 9.0, footprint));
        vec3 grit = lattice((turn * p - h * vec2(0.22, 0.34)) / 1.6) * (1.0 - smoothstep(0.5, 1.8, footprint));
        float rough = (0.35 + 0.38 * cliff) * (1.0 - 0.64 * snow) * (1.0 - lake);
        rough *= 1.0 - 0.60 * fineWeight;
        float reliefValue = 0.62 * bands.x + broad.x + 0.8 * fine.x + 0.65 * grit.x;
        vec2 slope = 0.42 * bands.yz + fine.yz + transpose(turn) * (broad.yz + 0.8 * grit.yz);
        base *= clamp(1.0 + rough * reliefValue, 0.48, 1.53);
        vec3 fractured = normalize(normal + rough * vec3(slope.x, 0.38 * bands.z, slope.y) * 0.32);
        float exposed = snow * (1.0 - smoothstep(0.40, 0.82, fractured.y));
        base = mix(base, rock, exposed * 0.68);
        normal = fractured;
    }

    float cosine = max(0.0, dot(normal, frame.sun.xyz));
    float visibility = 0.0;
    if (cosine > 0.0 && frame.sun.y > 0.0) {
        visibility = sunlightVisibility(h, fineWeight, footprint);
    }
    float ao = clamp(0.91 + 1.25 * data.convexity + 0.53 * data.ridge, 0.41, 1.26);
    vec3 sky = skylight() * vec3(1.48, 1.21, 1.0) * ao * (0.37 + 0.63 * normal.y);
    vec3 sun = sunlight(h * 0.001) * visibility;
    vec3 radiance = base * (sky + sun * cosine);
    if (lake > 0.0) {
        float grazing = pow(1.0 - clamp(-ray.y, 0.0, 1.0), 5.0);
        vec3 reflected = reflect(ray, normal);
        float highlight = pow(clamp(dot(reflected, frame.sun.xyz), 0.0, 1.0), 280.0);
        vec3 water = mix(photo * 0.76 + vec3(0.003, 0.015, 0.018), sky, 0.15 + 0.65 * grazing);
        radiance = mix(radiance, water + sun * highlight * 2.5, lake);
    }
    return radiance;
}

void main() {
    vec2 uv = worldPosition.xz / frame.world.x + 0.5;
    vec2 dx = dFdx(worldPosition.xz);
    vec2 dy = dFdy(worldPosition.xz);
    float footprint = max(length(dx), length(dy));
    vec3 ray = viewRay();
    float edge = max(abs(worldPosition.x), abs(worldPosition.z)) / frame.world.x;
    vec3 result;
    if (edge >= 0.5) {
        result = background(ray);
    } else {
        float fine = detailWeight(worldPosition.xz);
        Maps data = sampleTerrain(dx, dy, footprint, fine);
        vec3 surface = surfaceRadiance(data, footprint, fine, ray);
        float distanceKm = 0.001 * length(worldPosition - frame.eye.xyz);
        result = aerialPerspective(surface, ray, distanceKm, worldPosition.y * 0.001);
        // Ease the corners and vary the distant veil over the landscape so
        // the boundary of the photographic coverage is hidden in haze.
        if (edge > 0.13) {
            float away = length(worldPosition.xz - frame.eye.xz);
            float distant = smoothstep(4000.0, 25000.0, away);
            float radial = mix(edge, length(uv - 0.5), 0.67 * distant);
            float veil = lattice(worldPosition.xz / 9800.0).x * 0.045;
            float fade = smoothstep(0.36 - 0.16 * distant + veil, 0.5, radial);
            if (fade > 0.0) result = mix(result, background(ray), fade);
        }
    }
    if (frame.world.w == 1.0) {
        vec3 tint = 0.5 + 0.5 * cos(vec3(0.0, 2.1, 4.2) + 2.4 * lodLevel);
        result = mix(result, 0.44 * tint, 0.54);
    }
    color = displayColor(result);
}
