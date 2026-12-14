#ifndef FROG_REPEAT
#define FROG_REPEAT
// Reuse the rock map's linear repeat sampler to stay within the sixteen
// sampler budget even on the most texture-heavy terrain pipeline.
layout(set = 0, binding = 41) uniform sampler repeatLinear;
#endif
