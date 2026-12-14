#ifndef FROG_VISIBLE
#define FROG_VISIBLE
layout(push_constant) uniform Selection {
    uint firstGroup, firstTree, treeCount, heights;
}
selection;
struct Batch {
    uint vertices, count, vertexBase, instanceBase, start, capacity, mask, words;
};
layout(set = 0, binding = 24, std430) buffer Draws {
    Batch batches[32];
    uvec2 instances[];
};
layout(set = 0, binding = 30, std430) buffer Visibility {
    uint bits[];
};
#endif
