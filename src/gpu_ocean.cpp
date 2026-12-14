#include "gpu_internal.hpp"

namespace frog {
void Gpu::Impl::updateOcean(Slot& s, const Frame& f) {
    constexpr auto compute = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    constexpr auto surface = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    constexpr auto read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    auto cmd = s.cmd;
    if (f.ocean.x <= 0.f) {
        // The descriptor remains statically used by the terrain pipelines.
        barrier(cmd, s.sea, VK_IMAGE_LAYOUT_UNDEFINED, read, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                surface, 0, VK_ACCESS_SHADER_READ_BIT);
        return;
    }
    constexpr auto bind = VK_PIPELINE_BIND_POINT_COMPUTE;
    vkCmdBindDescriptorSets(cmd, bind, pipelineLayout, 0, 1, &s.bindings, 0, nullptr);
    vkCmdBindPipeline(cmd, bind, pipelines[SeaTransform]);
    VkMemoryBarrier fft{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    fft.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    fft.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    for (uint32_t axis = 0; axis < 2; ++axis) {
        vkCmdPushConstants(cmd, pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(axis), &axis);
        vkCmdDispatch(cmd, oceanSide, oceanBands, 1);
        vkCmdPipelineBarrier(cmd, compute, compute, 0, 1, &fft, 0, nullptr, 0, nullptr);
    }
    barrier(cmd, s.sea, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            compute, 0, VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdBindPipeline(cmd, bind, pipelines[SeaSurface]);
    vkCmdDispatch(cmd, oceanSide / 8, oceanSide / 8, oceanBands);
    barrier(cmd, s.sea, VK_IMAGE_LAYOUT_GENERAL, read, compute, surface,
            VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT);
}
} // namespace frog
