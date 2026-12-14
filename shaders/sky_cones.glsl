#ifndef FROG_SKY_CONES
#define FROG_SKY_CONES

// Build the 2x, 4x and 8x cone filters in the same workgroup. Each shorter
// strip repeats in longitude for seamless wrap with a single sampler.
shared vec4 cones[64];
void filterCones(ivec2 px, int side, int layer, vec4 color) {
    imageStore(cloudLight,ivec3(px,layer),color);
    int lane = int(gl_LocalInvocationIndex);
    ivec2 local = ivec2(gl_LocalInvocationID.xy);
    cones[lane] = color;
    int start = side/2;
    for (int stride = 1; stride <= 4; stride *= 2) {
        barrier();
        int scale = stride*2;
        if ((local.x % scale) == 0 && (local.y % scale) == 0) {
            vec4 sum = .25 * (cones[lane] + cones[lane+stride] +
                              cones[lane+stride*8] + cones[lane+stride*9]);
            cones[lane] = sum;
            for (int i = 0; i < scale; ++i) {
                ivec2 at = px / scale + ivec2(i*side/scale,start);
                imageStore(cloudLight,ivec3(at,layer),sum);
            }
        }
        start += side/(scale*2);
    }
}
#endif
