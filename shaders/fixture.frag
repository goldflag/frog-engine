#version 450
layout(location = 0) in vec2 uv;
layout(location = 1) flat in vec3 tint;
layout(location = 2) flat in vec2 run;
layout(location = 0) out vec4 color;
void main() {
    if (run.x > 0.) {
        float cell = .5 * (uv.y+1.) * run.x;
        float resolved = 1.-smoothstep(.12,.76,fwidth(cell));
        float lamp = abs(fract(cell)-.5);
        float dots = mix(1.,4.15*exp(-lamp*lamp*54.),resolved);
        float x2 = uv.x*uv.x;
        float halo = .16*exp(-x2*6.4);
        float glow = 1.55*exp(-x2*40.)*dots + halo;
        float falloff = .72+.28*sin(cell*.077+run.y*.035);
        color = vec4(tint * (glow*falloff),min(1.,glow));
        return;
    }
    float r2 = dot(uv, uv);
    float spikes = max(0.,1.-min(abs(uv.x),abs(uv.y))*22.);
    spikes *= spikes * (1.-smoothstep(.0,.89,r2));
    float glow = 2.12 * exp(-r2 * 64.) + .116 * exp(-r2 * 7.2) + .017*spikes;
    color = vec4(tint * glow, glow);
}
