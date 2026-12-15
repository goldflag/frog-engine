#include "gpu_internal.hpp"
#include "lake_banks.hpp"
#include <atomic>
#include <future>
#include <thread>

namespace frog {
VkPipeline Gpu::Impl::makeComputePipeline(const char* shader, VkPipelineLayout target) {
    auto words = readFile<uint32_t>(shaderDir / shader);
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    info.codeSize = words.size() * 4;
    info.pCode = words.data();
    VkComputePipelineCreateInfo pipeline{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    pipeline.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    pipeline.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipeline.stage.pName = "main";
    pipeline.layout = target;
    VK_TRY(vkCreateShaderModule(device, &info, nullptr, &pipeline.stage.module));
    VkPipeline result{};
    VkResult rc = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeline, nullptr, &result);
    vkDestroyShaderModule(device, pipeline.stage.module, nullptr);
    check(rc, shader);
    return result;
}

VkPipeline Gpu::Impl::makePipeline(int type) {
    const char* name[] = {"sky",     "terrain", "hud",     "city",    "mark", "tree", "vehicle",
                          "shore",   "city",    "mark",    "vehicle", "tree", "city", "mark", "tree",
                          "vehicle", "fixture", "fixture","deck","deck","deck","quay","quay","quay","bank","bank","bank","facade","facade","pedestrian","pedestrian","foot","grass","vehicle","rain","lightning","spray","sky","sky","sky","sky","sky","sky"};
    const char* fragment[] = {"sky",    "terrain", "hud",     "objects", "objects", "tree",  "objects",
                              "mirror", "mirror",  "mirror",  "mirror", "mirror_tree", nullptr, nullptr, "leaves",
                              nullptr,  "fixture", "fixture","objects","mirror",nullptr,"quay","mirror",nullptr,"bank","bank_mirror","bank_depth","facade",nullptr,"pedestrian",nullptr,"foot","grass","vehicle_blend","rain","lightning","spray","resolve","indirect","lens","halo","meter","present"};
    static_assert(std::size(name)==Cull && std::size(fragment)==Cull);
    const bool facade = type==Facades || type==FacadesDepth;
    const bool person = type == Walkers || type == WalkersDepth || type == FootShadow;
    const bool bolt = type == Lightning;
    const bool drops=type==Hydrometeors || type==Spindrift, translucent=drops || type==VehicleBlend || type==FootShadow;
    const bool terrain = type == Ground, hud = type == Hud, post = type >= Resolve && type <= Present,
               depthOnly = (type >= CityDepth && type <= CarsDepth) || type==DecksDepth || type==WaterfrontDepth || type==BanksDepth || type==FacadesDepth || type==WalkersDepth;
    const bool deck=(type>=Decks && type<=BanksDepth);
    static_assert(sizeof(BankCluster)==sizeof(Deck) && offsetof(BankCluster,span)==offsetof(Deck,grade)
                  && offsetof(BankCluster,style)==offsetof(Deck,kind));
    static_assert(sizeof(Quay)==sizeof(Deck) && offsetof(Quay,back)==offsetof(Deck,grade)
                  && offsetof(Quay,grade)==offsetof(Deck,kind));
    const bool lamps = type == Lamps || type == MirrorLamps;
    const bool mirror = (type >= MirrorLand && type <= MirrorForest) || type == MirrorLamps || type==MirrorDecks || type==MirrorWaterfront || type==MirrorBanks;
    const bool vehicle = type == Cars || type == CarsDepth || type == MirrorBoats || type == VehicleBlend;
    const bool landmark = type == MirrorMarks || type == Marks || type == MarksDepth || vehicle || person;
    const bool instances =
        type == MirrorCity || type == MirrorForest || type == City || type == CityDepth || type == Forest || type == ForestDepth;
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
    uint32_t stride = bolt ? sizeof(LightningSegment) : facade ? sizeof(FacadePart) : deck ? sizeof(Deck) :lamps       ? sizeof(Float4)
                      : landmark  ? sizeof(LandmarkVertex)
                      : instances ? 8
                      : terrain   ? sizeof(Patch)
                                  : sizeof(HudVertex);
    VkVertexInputBindingDescription binding[] = {
        {0, stride,
         (terrain || instances || lamps || bolt || deck || facade) ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX},
        {1, uint32_t(person ? sizeof(Pedestrian) : sizeof(Vehicle)), VK_VERTEX_INPUT_RATE_INSTANCE}};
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
        {6, 1, VK_FORMAT_R32_UINT, offsetof(Vehicle, color)},
        {7, 1, VK_FORMAT_R32_SFLOAT, offsetof(Vehicle, roll)}};
    std::array<VkVertexInputAttributeDescription,15> pose{};
    std::copy_n(mesh,4,pose.data());
    for (unsigned i=4;i<pose.size();++i)
        pose[i]={i,1,i<13 ? VK_FORMAT_R32G32B32A32_SFLOAT : VK_FORMAT_R32G32B32A32_UINT,16*(i-4)};
    const VkVertexInputAttributeDescription contact[]={pose[4],pose[5],pose[6],pose[7],pose[8],pose[12],pose[13]};
    const VkVertexInputAttributeDescription bridge[]={
        {0,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(Deck,ends)},
        {1,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(Deck,grade)},
        {2,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(Deck,kind)}};
    const VkVertexInputAttributeDescription part[]={
        {0,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(FacadePart,center)},
        {1,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(FacadePart,axes)},
        {2,0,VK_FORMAT_R32G32B32A32_UINT,offsetof(FacadePart,rgb)}};
    VkSpecializationMapEntry depthEntry{0, 0, sizeof(VkBool32)};
    VkBool32 enabled = true;
    VkSpecializationInfo depthConstant{1, &depthEntry, sizeof(enabled), &enabled};
    if (mirror)
        depthEntry.constantID = 1;
    if (type == ForestDepth || type == CarsDepth || type==DecksDepth || type==WaterfrontDepth || type==BanksDepth || type==FacadesDepth || type==WalkersDepth || (mirror && type != MirrorLand))
        stages[0].pSpecializationInfo = &depthConstant;
    if (type == MirrorLamps)
        stages[1].pSpecializationInfo = &depthConstant;
    if (temporal && !depthOnly && !post && !hud && !mirror && !lamps) {
        depthEntry.constantID = 2;
        stages[1].pSpecializationInfo = &depthConstant;
    }
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    if (bolt) {
        static_assert(sizeof(LightningSegment) == 2 * sizeof(Float4));
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = binding;
        vi.vertexAttributeDescriptionCount = 2;
        vi.pVertexAttributeDescriptions = bridge;
    } else if (person) {
        const bool feet = type == FootShadow;
        vi.vertexBindingDescriptionCount = feet ? 1 : 2;
        vi.pVertexBindingDescriptions = binding + (feet ? 1 : 0);
        vi.vertexAttributeDescriptionCount = feet ? uint32_t(std::size(contact)) : uint32_t(pose.size());
        vi.pVertexAttributeDescriptions = feet ? contact : pose.data();
    } else if (type != Sky && type != MirrorLand && !post && !drops && type != Grass) {
        vi.vertexBindingDescriptionCount = vehicle ? 2 : 1;
        vi.pVertexBindingDescriptions = binding;
        vi.vertexAttributeDescriptionCount = vehicle ? uint32_t(std::size(mesh)) : landmark ? 4 : (hud||deck||facade) ? 3 : 1;
        vi.pVertexAttributeDescriptions = facade?part:deck?bridge:landmark ? mesh : attr;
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
    depth.depthWriteEnable = !post && !hud && !lamps && !bolt && !translucent && type != Sky;
    depth.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState color{};
    color.colorWriteMask = 0xf;
    color.blendEnable = hud || translucent;
    if(translucent)color.colorWriteMask=0x7;
    color.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    color.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    color.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    color.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    if (lamps || bolt) {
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
    const bool hdr = temporal && type != Present && !hud;
    render.pColorAttachmentFormats = mirror ? &mirrorFormat : hdr ? &historyFormat : &colorFormat;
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
    std::atomic<int> next{};
    // A job only touches its own slot. The device and immutable layouts
    // are shared. Let all futures finish before tearing down a failed set,
    // including when the failure is a missing module during a hot reload.
    auto compile = [&] {
        constexpr const char* compute[]{"cull.comp.spv", "compact.comp.spv", "spectrum.comp.spv",
                                        "ocean.comp.spv", "vapor.comp.spv", "clouds.comp.spv", "cloud_resolve.comp.spv",
                                        "cloud_beams.comp.spv", "irradiance.comp.spv", "sky_view.comp.spv",
                                        "atmosphere.comp.spv","relief.comp.spv","uplift.comp.spv","aerial.comp.spv"};
        static_assert(std::size(compute) == PipelineCount - Cull);
        for (;;) {
            int i = next.fetch_add(1, std::memory_order_relaxed);
            if (i >= PipelineCount)
                break;
            if (i >= Cull) {
                fresh[i] = makeComputePipeline(compute[i - Cull], i == AtmosphereTable ? airLayout : pipelineLayout);
                continue;
            }
            if (!temporal && i >= Resolve)
                continue;
            if (!cities && i >= Decks && i <= FootShadow &&
                !(hasCity && (i == Facades || i == FacadesDepth)))
                continue;
            if (!moving && i >= Walkers && i <= FootShadow)
                continue;
            fresh[i] = makePipeline(i);
        }
    };
    try {
        auto lanes = std::clamp(std::thread::hardware_concurrency(), 1u, 5u);
        std::vector<std::future<void>> workers;
        // Keep the desktop responsive while the driver compiles the first
        // set. Offscreen users have no SDL window or events to service.
        const bool pump = surface && SDL_IsMainThread();
        for (unsigned i = pump ? 0u : 1u; i < lanes; ++i)
            workers.push_back(std::async(std::launch::async, compile));
        if (!pump)
            compile();
        for (auto& w : workers) {
            while (pump && w.wait_for(std::chrono::milliseconds(40)) != std::future_status::ready)
                SDL_PumpEvents();
            w.get();
        }
        VK_TRY(vkDeviceWaitIdle(device));
    } catch (...) {
        for (auto pipeline : fresh)
            vkDestroyPipeline(device, pipeline, nullptr);
        throw;
    }
    for (auto p : pipelines)
        vkDestroyPipeline(device, p, nullptr);
    pipelines = fresh;
    noiseReady=false;
    historyFrames = 0;
}
} // namespace frog
