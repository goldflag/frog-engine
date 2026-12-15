#include "gpu_internal.hpp"

namespace frog {
namespace {
constexpr unsigned postBindings = 10;
}
void Gpu::Impl::initTemporal() {
    std::array<VkDescriptorSetLayoutBinding, postBindings> entries{};
    for (unsigned i = 0; i < entries.size(); i++) {
        entries[i].binding = i;
        entries[i].descriptorCount = 1;
        entries[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
        entries[i].descriptorType =
            i ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    }
    VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    info.bindingCount = entries.size();
    info.pBindings = entries.data();
    VK_TRY(vkCreateDescriptorSetLayout(device, &info, nullptr, &postSetLayout));
    VkPipelineLayoutCreateInfo pipe{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pipe.setLayoutCount = 1;
    pipe.pSetLayouts = &postSetLayout;
    VK_TRY(vkCreatePipelineLayout(device, &pipe, nullptr, &postLayout));
    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.minFilter = si.magFilter = VK_FILTER_NEAREST;
    VK_TRY(vkCreateSampler(device, &si, nullptr, &nearest));
    si.minFilter = si.magFilter = VK_FILTER_LINEAR;
    VK_TRY(vkCreateSampler(device, &si, nullptr, &linear));
    for (auto& slot : slots) {
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = descriptors;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &postSetLayout;
        VK_TRY(vkAllocateDescriptorSets(device, &alloc, &slot.post));
    }
}
void Gpu::Impl::bindTemporal() {
    // Only the immediately preceding slot's resolved, unlabelled scene is
    // retained. The HUD never enters history, even while the camera is still.
    static_assert(inFlight == 2);
    for (unsigned i = 0; i < inFlight; i++) {
        auto& s = slots[i];
        VkDescriptorBufferInfo uniform{s.uniforms.buffer, 0, sizeof(Frame)};
        constexpr auto sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkDescriptorImageInfo images[]{
            {nearest, s.scene.view, sampled},
            {nearest, s.depth.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL},
            {linear, slots[i ^ 1].history.view, sampled},
            {linear, s.history.view, sampled},
            {linear, s.lens.view, sampled},
            {linear, s.halo.view, sampled},
            {nearest, slots[i ^ 1].meter.view, sampled},
            {nearest, s.meter.view, sampled},
            {linear, s.clouds.view, sampled}};
        static_assert(std::size(images) + 1 == postBindings);
        VkWriteDescriptorSet write[postBindings]{};
        for (unsigned k = 0; k < postBindings; k++) {
            auto& w = write[k];
            w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            w.dstSet = s.post;
            w.dstBinding = k;
            w.descriptorCount = 1;
            if (k == 0) {
                w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
                w.pBufferInfo = &uniform;
            } else {
                w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
                w.pImageInfo = &images[k - 1];
            }
        }
        vkUpdateDescriptorSets(device, postBindings, write, 0, nullptr);
    }
    historyFrames = 0;
    historyReady = false;
}
void Gpu::Impl::resolve(Slot& s, Image& target) {
    auto cmd = s.cmd;
    constexpr auto frag = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    constexpr auto output = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    constexpr auto sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr auto color = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    constexpr auto depth = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    constexpr auto read = VK_ACCESS_SHADER_READ_BIT;
    constexpr auto write = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    constexpr auto tests =
        VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    vkCmdEndRendering(cmd);
    mark(s,Scene);
    barrier(cmd, s.scene, color, sampled, output, frag, write, read);
    barrier(cmd, s.depth, depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, tests, frag,
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, read);
    if (!historyReady) {
        barrier(cmd, slots[current ^ 1].history, VK_IMAGE_LAYOUT_UNDEFINED, sampled,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, frag, 0, read);
        barrier(cmd, slots[current ^ 1].meter, VK_IMAGE_LAYOUT_UNDEFINED, sampled,
                VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, frag, 0, read);
        historyReady = true;
    }
    VkRenderingAttachmentInfo dest{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    dest.imageLayout = color;
    dest.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    dest.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingInfo pass{VK_STRUCTURE_TYPE_RENDERING_INFO};
    pass.layerCount = 1;
    pass.colorAttachmentCount = 1;
    pass.pColorAttachments = &dest;
    constexpr auto graphics = VK_PIPELINE_BIND_POINT_GRAPHICS;
    auto viewport = [&](VkExtent2D size) {
        pass.renderArea.extent = size;
        VkViewport view{0, 0, float(size.width), float(size.height), 0, 1};
        vkCmdSetViewport(cmd, 0, 1, &view);
        vkCmdSetScissor(cmd, 0, 1, &pass.renderArea);
    };
    auto filter = [&](Image& destImage, VkExtent2D size, RenderPass stage) {
        // Resolve follows any previous frame's history read. Lens follows
        // this frame's read of the temporary indirect image.
        barrier(cmd, destImage, stage == Lens ? sampled : VK_IMAGE_LAYOUT_UNDEFINED, color,
                frag, output, stage == Lens ? read : 0, write);
        dest.imageView = destImage.view;
        viewport(size);
        vkCmdBeginRendering(cmd, &pass);
        vkCmdBindPipeline(cmd, graphics, pipelines[stage]);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRendering(cmd);
        barrier(cmd, destImage, color, sampled, output, frag, write, read);
    };
    auto size = reduce4(extentPx.width, extentPx.height);
    vkCmdBindDescriptorSets(cmd, graphics, postLayout, 0, 1, &s.post, 0, nullptr);
    // Until the lens reduction, this quarter-size image is free scratch
    // space for the horizon integral. Resolve reads and depth-filters it.
    filter(s.lens, size, Indirect);
    filter(s.history, {extentPx.width, extentPx.height}, Resolve);
    mark(s,Temporal);
    // Develop the lens from the resolved image, outside the history loop.
    filter(s.lens, size, Lens);
    filter(s.halo, reduce4(size.width, size.height), Halo);
    filter(s.meter, {1, 1}, Meter);
    viewport({extentPx.width, extentPx.height});
    // The first layout transition of an acquired image must be ordered
    // after the queue wait at COLOR_ATTACHMENT_OUTPUT.
    barrier(cmd, target, VK_IMAGE_LAYOUT_UNDEFINED, color, output, output, 0, write);
    dest.imageView = target.view;
    vkCmdBeginRendering(cmd, &pass);
    vkCmdBindPipeline(cmd, graphics, pipelines[Present]);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdBindDescriptorSets(cmd, graphics, pipelineLayout, 0, 1, &s.bindings, 0, nullptr);
}
} // namespace frog
