#version 450
layout(location=0) in vec4 grid;
layout(set=0,binding=0,std140) uniform Frame {
    mat4 viewProj;
    vec4 eye, rightTan, upTan, forwardTime, sun, viewport, world;
} frame;
layout(set=0,binding=1) uniform sampler2D heights;
layout(set=0,binding=4) uniform sampler2D detailHeight;
layout(location=0) out vec3 worldPosition;
layout(location=1) out float lodLevel;

void main() {
    // Nested square rings, sharing one index buffer. The outside band collapses pairs
    // of vertices onto exactly the world lattice used by the next coarser ring.
    vec2 cell = grid.xy + vec2(gl_VertexIndex % 65, gl_VertexIndex / 65);
    float spacing = grid.z;
    vec2 vertex = floor(frame.eye.xz / spacing) + cell;
    vec2 delta = abs(vertex - frame.eye.xz / spacing);
    float ring = max(delta.x, delta.y);
    // As the camera climbs, collapse the innermost mesh before the CPU
    // drops it. The parent cannot start moving until its child is gone.
    float altitudeMorph = smoothstep(0.5, 1.0, frame.viewport.z / spacing);
    float morph = max(smoothstep(182., 250., ring), altitudeMorph);
    vec2 p = mix(vertex, floor(vertex * .5) * 2., morph) * spacing;
    vec2 uv = p / frame.world.x + .5;
    vec2 dist = abs(p - frame.eye.xz);
    // Identical sampling on either side of the shared edge, including while moving.
    float d = max(dist.x,dist.y);
    float mip = max(0., log2(max(1., d) / 7800.));
    float h = textureLod(heights, uv, mip).r * 65535.;
    if(frame.eye.w > 0.0) {
        float weight = (1.0-smoothstep(9900.,12000.,max(abs(p.x),abs(p.y))))
                     * (1.0-smoothstep(9000.,20000.,length(dist)));
        if(weight>0.) {
            float detailMip = max(0.,log2(max(1.,d)/2400.));
            h=mix(h,textureLod(detailHeight,p/frame.eye.w+.5,detailMip).r * 65535.,weight);
        }
    }
    h = mix(h, 550., smoothstep(53000.,64000.,max(abs(p.x),abs(p.y))));
    worldPosition = vec3(p.x,h,p.y);
    vec3 rel = worldPosition - frame.eye.xyz;
    rel.y -= .5 * frame.world.y * dot(rel.xz,rel.xz);
    gl_Position = frame.viewProj * vec4(rel,1.);
    lodLevel = grid.w;
}
