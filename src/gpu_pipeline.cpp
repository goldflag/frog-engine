#include "gpu_internal.hpp"

namespace frog {
VkPipeline Gpu::Impl::makeComputePipeline(const char* shader) {
    auto words = readFile<uint32_t>(shaderDir / shader);
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = words.size() * 4;
    info.pCode = words.data();
    VkComputePipelineCreateInfo pipeline{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pipeline.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    pipeline.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipeline.stage.pName = "main";
    pipeline.layout = pipelineLayout;
    VK_TRY(vkCreateShaderModule(device, &info, nullptr, &pipeline.stage.module));
    VkPipeline result{};
    VkResult rc = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeline, nullptr, &result);
    vkDestroyShaderModule(device, pipeline.stage.module, nullptr);
    check(rc, shader);
    return result;
}

VkPipeline Gpu::Impl::makePipeline(int type) {
    const char* name[] = {"sky",     "terrain", "hud",     "city",    "mark", "tree", "vehicle",
                          "shore",   "city",    "mark",    "vehicle", "city", "mark", "tree",
                          "vehicle", "fixture", "fixture", "sky",     "sky"};
    const char* fragment[] = {"sky",    "terrain", "hud",     "objects", "objects", "tree",  "objects",
                              "mirror", "mirror",  "mirror",  "mirror",  nullptr,   nullptr, "leaves",
                              nullptr,  "fixture", "fixture", "resolve", "present"};
    const bool terrain = type == Ground, hud = type == Hud, post = type == Resolve || type == Present,
               depthOnly = type >= CityDepth && type <= CarsDepth;
    const bool lamps = type == Lamps || type == MirrorLamps;
    const bool mirror = (type >= MirrorLand && type <= MirrorBoats) || type == MirrorLamps;
    const bool vehicle = type == Cars || type == CarsDepth || type == MirrorBoats;
    const bool landmark = type == MirrorMarks || type == Marks || type == MarksDepth || vehicle;
    const bool instances =
        type == MirrorCity || type == City || type == CityDepth || type == Forest || type == ForestDepth;
    const auto vs = readFile<uint32_t>(shaderDir / (std::string(name[type]) + ".vert.spv"));
    std::vector<uint32_t> fsCode;
    if (fragment[type])
        fsCode = readFile<uint32_t>(shaderDir / (std::string(fragment[type]) + ".frag.spv"));
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < (fragment[type] ? 2 : 1); ++i) {
        const auto& words = i ? fsCode : vs;
        VkShaderModuleCreateInfo module{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        module.codeSize = words.size() * sizeof(uint32_t);
        module.pCode = words.data();
        stages[i] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
        stages[i].pName = "main";
        auto res = vkCreateShaderModule(device, &module, nullptr, &stages[i].module);
        if (res != VK_SUCCESS && i)
            vkDestroyShaderModule(device, stages[0].module, nullptr);
        check(res, "Loading shader");
    }
    uint32_t stride = lamps       ? sizeof(Float4)
                      : landmark  ? sizeof(LandmarkVertex)
                      : instances ? 8
                      : terrain   ? sizeof(Patch)
                                  : sizeof(HudVertex);
    VkVertexInputBindingDescription binding[] = {
        {0, stride,
         (terrain || instances || lamps) ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX},
        {1, sizeof(Vehicle), VK_VERTEX_INPUT_RATE_INSTANCE}};
    const VkVertexInputAttributeDescription attr[] = {
        {0, 0,
         instances ? VK_FORMAT_R32G32_UINT
                   : ((terrain || lamps) ? VK_FORMAT_R32G32B32A32_SFLOAT : VK_FORMAT_R32G32_SFLOAT),
         0},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(HudVertex, u)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(HudVertex, r)}};
    const VkVertexInputAttributeDescription mesh[] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(LandmarkVertex, x)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(LandmarkVertex, nx)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(LandmarkVertex, u)},
        {3, 0, VK_FORMAT_R32G32_UINT, offsetof(LandmarkVertex, color)},
        {4, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Vehicle, x)},
        {5, 1, VK_FORMAT_R32_SFLOAT, offsetof(Vehicle, pitch)},
        {6, 1, VK_FORMAT_R32_UINT, offsetof(Vehicle, color)}};
    VkSpecializationMapEntry depthEntry{0, 0, sizeof(VkBool32)};
    VkBool32 enabled = true;
    VkSpecializationInfo depthConstant{1, &depthEntry, sizeof(enabled), &enabled};
    if (mirror)
        depthEntry.constantID = 1;
    if (type == CarsDepth || (mirror && type != MirrorLand))
        stages[0].pSpecializationInfo = &depthConstant;
    if (terrain && temporal) {
        depthEntry.constantID = 2;
        stages[1].pSpecializationInfo = &depthConstant;
    }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    if (type != Sky && type != MirrorLand && !post) {
        vi.vertexBindingDescriptionCount = vehicle ? 2 : 1;
        vi.pVertexBindingDescriptions = binding;
        vi.vertexAttributeDescriptionCount = vehicle ? 7 : landmark ? 4 : hud ? 3 : 1;
        vi.pVertexAttributeDescriptions = landmark ? mesh : attr;
    }
    VkPipelineInputAssemblyStateCreateInfo assembly{
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    raster.polygonMode = VK_POLYGON_MODE_FILL;
    raster.lineWidth = 1;
    raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    raster.cullMode = terrain ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = (depthOnly || mirror) ? VK_SAMPLE_COUNT_1_BIT : samples;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = !hud && !post;
    depth.depthWriteEnable = !post && !hud && !lamps && type != Sky;
    depth.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState color{};
    color.colorWriteMask = 0xf;
    color.blendEnable = hud;
    color.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    color.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    color.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    color.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    if (lamps) {
        color.blendEnable = true;
        color.srcColorBlendFactor = color.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        if (!mirror)
            color.colorWriteMask = 0x7;
    }
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = depthOnly ? 0 : 1;
    blend.pAttachments = &color;
    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkPipelineRenderingCreateInfo render{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    render.colorAttachmentCount = depthOnly ? 0 : 1;
    render.pColorAttachmentFormats = mirror ? &mirrorFormat : type == Resolve ? &historyFormat : &colorFormat;
    render.depthAttachmentFormat = post || (temporal && hud) ? VK_FORMAT_UNDEFINED
                                   : depthOnly               ? shadowFormat
                                                             : depthFormat;
    VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pi.pNext = &render;
    pi.pStages = stages;
    pi.stageCount = fragment[type] ? 2 : 1;
    pi.pVertexInputState = &vi;
    pi.pInputAssemblyState = &assembly;
    pi.pViewportState = &vp;
    pi.pRasterizationState = &raster;
    pi.pMultisampleState = &ms;
    pi.pDepthStencilState = &depth;
    pi.pColorBlendState = &blend;
    pi.pDynamicState = &dynamic;
    pi.layout = post ? postLayout : pipelineLayout;
    VkPipeline result{};
    auto rc = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pi, nullptr, &result);
    for (auto& s : stages)
        vkDestroyShaderModule(device, s.module, nullptr);
    check(rc, name[type]);
    return result;
}

void Gpu::Impl::loadPipelines() {
    std::array<VkPipeline, PipelineCount> fresh{};
    try {
        for (int i = 0; i < (temporal ? Cull : Resolve); i++)
            fresh[i] = makePipeline(i);
        fresh[Cull] = makeComputePipeline("cull.comp.spv");
        fresh[Compact] = makeComputePipeline("compact.comp.spv");
    } catch (...) {
        for (auto pipeline : fresh)
            vkDestroyPipeline(device, pipeline, nullptr);
        throw;
    }
    VK_TRY(vkDeviceWaitIdle(device));
    for (auto p : pipelines)
        vkDestroyPipeline(device, p, nullptr);
    pipelines = fresh;
    historyFrames = 0;
}
} // namespace frog
