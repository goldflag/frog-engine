#include "gpu_internal.hpp"

namespace frog {
namespace {
constexpr uint32_t atmosphereWidth = 192;
constexpr uint32_t atmosphereHeight = 64;
constexpr uint32_t profiles = 2;
constexpr uint32_t airBinding = 48;
}

// Only this one-off pass writes the atmosphere tables. Give it a small,
// separate layout so the flight renderer needs only four storage images.
void Gpu::Impl::makeAtmosphereTables() {
    auto& lut = textures[airBinding-1];
    lut=image(atmosphereWidth, atmosphereHeight, historyFormat,
              VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, 1, 3*profiles);
    VkDescriptorSetLayoutBinding bindings[]{
        {0,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr},
        {1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr}};
    VkDescriptorSetLayoutCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    info.bindingCount = std::size(bindings);
    info.pBindings = bindings;
    VK_TRY(vkCreateDescriptorSetLayout(device,&info,nullptr,&airSetLayout));
    VkPipelineLayoutCreateInfo pipeline{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pipeline.setLayoutCount = 1;
    pipeline.pSetLayouts = &airSetLayout;
    VkPushConstantRange mode{VK_SHADER_STAGE_COMPUTE_BIT,0,4};
    pipeline.pushConstantRangeCount = 1;
    pipeline.pPushConstantRanges=&mode;
    VK_TRY(vkCreatePipelineLayout(device,&pipeline,nullptr,&airLayout));
    VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    alloc.descriptorPool = descriptors;
    alloc.descriptorSetCount = 1;
    alloc.pSetLayouts = &airSetLayout;
    VK_TRY(vkAllocateDescriptorSets(device,&alloc,&airSet));
    auto bind=[&](VkDescriptorSet set,uint32_t index,VkDescriptorType type, VkSampler sampler, VkImageLayout state) {
        VkDescriptorImageInfo imageInfo{sampler,lut.view,state};
        VkWriteDescriptorSet w{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet=set;
        w.dstBinding=index;
        w.descriptorCount=1;
        w.descriptorType=type;
        w.pImageInfo=&imageInfo;
        vkUpdateDescriptorSets(device,1,&w,0,nullptr);
    };
    bind(airSet,0,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,VK_NULL_HANDLE,VK_IMAGE_LAYOUT_GENERAL);
    bind(airSet,1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,samplers[10],VK_IMAGE_LAYOUT_GENERAL);
    for (auto& s : slots)
        bind(s.bindings,airBinding,VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,VK_NULL_HANDLE,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}
void Gpu::Impl::generateAtmosphere(VkCommandBuffer cmd) {
    auto& lut = textures[airBinding-1];
    constexpr auto compute=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    constexpr auto general=VK_IMAGE_LAYOUT_GENERAL;
    constexpr auto rw=VK_ACCESS_SHADER_WRITE_BIT|VK_ACCESS_SHADER_READ_BIT;
    constexpr auto bind=VK_PIPELINE_BIND_POINT_COMPUTE;
    vkCmdBindPipeline(cmd,bind,pipelines[AtmosphereTable]);
    vkCmdBindDescriptorSets(cmd,bind,airLayout,0,1,&airSet,0,nullptr);
    barrier(cmd,lut,VK_IMAGE_LAYOUT_UNDEFINED,general,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,compute,0,rw);
    for (uint32_t layer=0;layer<3;++layer) {
        if (layer)
            barrier(cmd,lut,general,general,compute,compute,rw,rw);
        vkCmdPushConstants(cmd,airLayout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(layer),&layer);
        // The sun uses one thread per texel. For diffuse light each texel
        // integrates over a workgroup of incident directions, at half size.
        uint32_t stride = layer == 0 ? 8 : 2;
        vkCmdDispatch(cmd,atmosphereWidth/stride,atmosphereHeight/stride,profiles);
    }
    barrier(cmd,lut,general,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,compute,
            compute|VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,rw,VK_ACCESS_SHADER_READ_BIT);
}

// The immutable density basis belongs to the device. The integrated
// radiance and distance layers belong to the frame currently being drawn.
void Gpu::Impl::weatherTargets(Slot& s) {
    const uint32_t width = (extentPx.width + 1) / 2, height = (extentPx.height + 1) / 2;
    // Resolved colour/distances in layers 0 and 1, the current march in
    // layers 2 and 3. After the resolve, the last two layers are scratch
    // space for cumulative extinction and lighting under the main deck.
    s.clouds = image(width,height,historyFormat,VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,1,4);
    // Sun columns, reflected clouds, waterline sky, eye-height sky,
    // two terrain shadow cascades, uplift, irradiance, far sun columns
    // and the view of the ground from altitude.
    s.weatherLight = image(weatherSide,weatherSide,historyFormat,VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,1,8);
    VkDescriptorImageInfo info[]={
        {VK_NULL_HANDLE,s.clouds.view,VK_IMAGE_LAYOUT_GENERAL},
        {VK_NULL_HANDLE,s.clouds.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {VK_NULL_HANDLE,s.weatherLight.view,VK_IMAGE_LAYOUT_GENERAL},
        {VK_NULL_HANDLE,s.weatherLight.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}
    };
    VkWriteDescriptorSet writes[4]{};
    for(uint32_t i=0;i<4;++i) {
        auto& w=writes[i];
        w={VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        w.dstSet=s.bindings;
        w.dstBinding=44+i;
        w.descriptorCount=1;
        w.descriptorType=(i&1)?VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE:VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        w.pImageInfo=info+i;
    }
    vkUpdateDescriptorSets(device,4,writes,0,nullptr);
}

void Gpu::Impl::bindCloudHistory() {
    static_assert(inFlight == 2);
    weatherInitialized = false;
    for (unsigned i = 0; i < inFlight; ++i) {
        VkDescriptorImageInfo image{VK_NULL_HANDLE, slots[i ^ 1].clouds.view,
                                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        write.dstSet = slots[i].bindings;
        write.dstBinding = 49;
        write.descriptorCount = 1;
        write.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        write.pImageInfo = &image;
        vkUpdateDescriptorSets(device,1,&write,0,nullptr);
    }
}

void Gpu::Impl::atmosphere(Slot& s, const Frame& frame) {
    constexpr auto top=VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, compute=VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    constexpr auto fragment=VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    constexpr auto read=VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    auto cmd=s.cmd;
    constexpr auto bind=VK_PIPELINE_BIND_POINT_COMPUTE;
    constexpr auto readers = compute | fragment;
    if (!weatherInitialized) {
        barrier(cmd,slots[current ^ 1].clouds,VK_IMAGE_LAYOUT_UNDEFINED,read,top,compute,0,VK_ACCESS_SHADER_READ_BIT);
        weatherInitialized = true;
    }
    if (!noiseReady)
        generateAtmosphere(cmd);
    const bool localSky = frame.eye.y < skyCeilingMetres;
    const bool clouds = frame.hasCloudDeck();
    // A visibility report can also describe fog beneath a clear sky.
    const bool fog = localSky && frame.stream.w>0.f && frame.weather.w>.45f &&
                     frame.weather.y<2300.f && frame.weather.z<1450.f;
    if(!noiseReady || localSky)
        vkCmdBindDescriptorSets(cmd,bind,pipelineLayout,0,1,&s.bindings,0,nullptr);
    if(!noiseReady) {
        auto& noise=textures[41];
        barrier(cmd,noise,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,top,compute,0,VK_ACCESS_SHADER_WRITE_BIT);
        vkCmdBindPipeline(cmd,bind,pipelines[SeedVapor]);
        vkCmdDispatch(cmd,vaporSide/4,vaporSide/4,vaporSide/4);
        barrier(cmd,noise,VK_IMAGE_LAYOUT_GENERAL,read,compute,compute|fragment,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
        noiseReady=true;
    }
    if (!clouds && !fog)
        barrier(cmd,s.clouds,VK_IMAGE_LAYOUT_UNDEFINED,read,readers,readers,0,VK_ACCESS_SHADER_READ_BIT);
    if (!localSky) {
        barrier(cmd,s.weatherLight,VK_IMAGE_LAYOUT_UNDEFINED,read,top,fragment,0,VK_ACCESS_SHADER_READ_BIT);
        return;
    }
    barrier(cmd,s.weatherLight,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,top,compute,0,VK_ACCESS_SHADER_WRITE_BIT);
    if(frame.season.w>0.f){
        static_assert(weatherSide==384);
        vkCmdBindPipeline(cmd,bind,pipelines[ReliefLight]);
        vkCmdDispatch(cmd,weatherSide,2,1);
        barrier(cmd,s.weatherLight,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,compute,compute,
                VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_WRITE_BIT);
    }
    vkCmdBindPipeline(cmd,bind,pipelines[SkyView]);
    vkCmdDispatch(cmd,weatherSide/8,weatherSide/16,2);
    if (!clouds && !fog) {
        barrier(cmd,s.weatherLight,VK_IMAGE_LAYOUT_GENERAL,read,compute,fragment,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
        return;
    }
    barrier(cmd,s.clouds,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_GENERAL,readers,compute,0,VK_ACCESS_SHADER_WRITE_BIT);
    barrier(cmd,s.weatherLight,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,compute,compute,
            VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
    if (clouds) {
        vkCmdBindPipeline(cmd,bind,pipelines[Uplift]);
        static_assert(weatherSide % 32 == 0);
        vkCmdDispatch(cmd,weatherSide/32,weatherSide/32,1);
        barrier(cmd,s.weatherLight,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,compute,compute,
                VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
        // The main view and the waterline hemisphere both sample the
        // transmission of the upper cloud bank when shading lower fragments.
        vkCmdBindPipeline(cmd,bind,pipelines[CloudBeams]);
        static_assert(weatherSide%16==0);
        vkCmdDispatch(cmd,weatherSide/8,weatherSide/8,1);
        barrier(cmd,s.weatherLight,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,compute,compute,
                VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
        vkCmdBindPipeline(cmd,bind,pipelines[CloudLighting]);
        vkCmdDispatch(cmd,weatherSide/8,weatherSide/16,1);
        barrier(cmd,s.weatherLight,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,compute,compute,
                VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
        vkCmdBindPipeline(cmd,bind,pipelines[IntegrateClouds]);
        const unsigned coverage = frame.cloudHistory.w > 0.f ? 32 : 16;
        vkCmdDispatch(cmd,(extentPx.width+coverage-1)/coverage,(extentPx.height+coverage-1)/coverage,1);
        if (frame.cloudHistory.w > 0.f) {
            barrier(cmd,s.clouds,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,compute,compute,
                    VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT);
            vkCmdBindPipeline(cmd,bind,pipelines[ResolveClouds]);
            vkCmdDispatch(cmd,(extentPx.width+15)/16,(extentPx.height+15)/16,1);
        }
    }
    // The aerial volume reads the sun columns and precipitation
    // field and reuses the scratch layers of the cloud buffer.
    if (clouds)
        barrier(cmd,s.clouds,VK_IMAGE_LAYOUT_GENERAL,VK_IMAGE_LAYOUT_GENERAL,compute,compute,
                VK_ACCESS_SHADER_READ_BIT|VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_WRITE_BIT);
    vkCmdBindPipeline(cmd,bind,pipelines[AerialVolume]);
    vkCmdDispatch(cmd,(extentPx.width+31)/32,(extentPx.height+31)/32,1);
    barrier(cmd,s.weatherLight,VK_IMAGE_LAYOUT_GENERAL,read,compute,fragment,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
    barrier(cmd,s.clouds,VK_IMAGE_LAYOUT_GENERAL,read,compute,readers,VK_ACCESS_SHADER_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT);
}
} // namespace frog
