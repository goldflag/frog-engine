#ifndef FROG_APRON_GRADE
#define FROG_APRON_GRADE
// Same support as airside::grade. Compute the local chart before the
// runway height pass so the measured strip always takes precedence.
float apronRect(vec2 q, vec2 halfExtent) {
    vec2 edge = abs(q) - halfExtent;
    return max(edge.x, edge.y);
}
float apronGrade(vec2 angle, float dist, float original) {
    vec4 field = atlas.apron;
    vec2 q = field.xy + angle * vec2(field.z, 6371000.);
    bool sf = field.w < 4.;
    float a = radians(sf ? 27.9 : -30.);
    float c = cos(a), s = sin(a);
    q = mat2(c, -s, s, c) * q;
    float d = sf ? apronRect(q - vec2(-172., 65.), vec2(665., 646.))
                 : min(apronRect(q - vec2(474., -130.), vec2(610., 828.)),
                       apronRect(q - vec2(-1115., -221.), vec2(410., 580.)));
    return mix(original, field.w, (1. - smoothstep(0., 59., d)) * (1. - smoothstep(8500., 11000., dist)));
}
#endif
