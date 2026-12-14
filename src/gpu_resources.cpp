#include "gpu_internal.hpp"

namespace frog {
uint32_t Gpu::Impl::memoryType(uint32_t mask, VkMemoryPropertyFlags wanted) {
    for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
        if ((mask & (1u << i)) && (memory.memoryTypes[i].propertyFlags & wanted) == wanted)
            return i;
    throw std::runtime_error("GPU has no memory type with the required properties");
}
Buffer Gpu::Impl::buffer(VkDeviceSize bytes, VkBufferUsageFlags usage, bool local) {
    Buffer b;
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = bytes;
    ci.usage = usage;
    VK_TRY(vkCreateBuffer(device, &ci, nullptr, &b.buffer));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, b.buffer, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memoryType(req.memoryTypeBits, local ? VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
                                                              : VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                                    VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VK_TRY(vkAllocateMemory(device, &ai, nullptr, &b.memory));
    b.bytes = req.size;
    allocated += b.bytes;
    VK_TRY(vkBindBufferMemory(device, b.buffer, b.memory, 0));
    if (!local)
        VK_TRY(vkMapMemory(device, b.memory, 0, bytes, 0, &b.map));
    return b;
}
void Gpu::Impl::makeView(Image& img, VkFormat fmt) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = img.image;
    vi.viewType = img.layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange = {fmt == depthFormat || fmt == shadowFormat ? VK_IMAGE_ASPECT_DEPTH_BIT
                                                                     : VK_IMAGE_ASPECT_COLOR_BIT,
                           0, img.mips, 0, img.layers};
    VK_TRY(vkCreateImageView(device, &vi, nullptr, &img.view));
}
Image Gpu::Impl::image(uint32_t w, uint32_t h, VkFormat format, VkImageUsageFlags usage, uint32_t mips,
                       uint32_t layers, VkSampleCountFlagBits sampleCount) {
    Image img;
    img.mips = mips;
    img.layers = layers;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.extent = {w, h, 1};
    ci.format = format;
    ci.mipLevels = mips;
    ci.arrayLayers = layers;
    ci.samples = sampleCount;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage;
    VK_TRY(vkCreateImage(device, &ci, nullptr, &img.image));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(device, img.image, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_TRY(vkAllocateMemory(device, &ai, nullptr, &img.memory));
    img.bytes = req.size;
    allocated += img.bytes;
    VK_TRY(vkBindImageMemory(device, img.image, img.memory, 0));
    makeView(img, format);
    return img;
}
void Gpu::Impl::destroy(Buffer& b) {
    if (b.map)
        vkUnmapMemory(device, b.memory);
    vkDestroyBuffer(device, b.buffer, nullptr);
    vkFreeMemory(device, b.memory, nullptr);
    allocated -= b.bytes;
    b = {};
}
void Gpu::Impl::destroy(Image& img) {
    vkDestroyImageView(device, img.view, nullptr);
    if (img.memory) {
        vkDestroyImage(device, img.image, nullptr);
        vkFreeMemory(device, img.memory, nullptr);
    }
    allocated -= img.bytes;
    img = {};
}

void Gpu::Impl::upload(int binding, const void* data, size_t bytes, uint32_t w, uint32_t h, VkFormat format) {
    auto& tex = textures[binding - 1];
    bool packed = format == VK_FORMAT_BC7_SRGB_BLOCK || format == VK_FORMAT_BC7_UNORM_BLOCK ||
                  format == VK_FORMAT_BC5_UNORM_BLOCK;
    uint32_t levels = (binding == 3 || binding == 25) ? 1u
                      : packed                        ? std::bit_width(std::min(w, h)) - 2
                                                      : std::bit_width(std::max(w, h));
    VkFormatProperties caps;
    vkGetPhysicalDeviceFormatProperties(physical, format, &caps);
    const VkFormatFeatureFlags mips = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                                      VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    ensure(packed || levels == 1 || (caps.optimalTilingFeatures & mips) == mips,
           "Missing filtered texture blits");
    tex =
        image(w, h, format,
              VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
              levels);
    Buffer stage = buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(stage.map, data, bytes);
    VkCommandBuffer cmd = slots.front().cmd;
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(cmd, &begin));
    constexpr auto srcLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    constexpr auto dstLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto transfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
    barrier(cmd, tex, VK_IMAGE_LAYOUT_UNDEFINED, dstLayout, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, transfer, 0,
            VK_ACCESS_TRANSFER_WRITE_BIT, 0, levels);
    if (packed) {
        std::vector<VkBufferImageCopy> copies(levels);
        size_t offset = 0;
        for (uint32_t i = 0; i < levels; i++) {
            copies[i].bufferOffset = offset;
            copies[i].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
            copies[i].imageExtent = {w >> i, h >> i, 1};
            offset += size_t(w >> i) * (h >> i);
        }
        ensure(offset == bytes, "Incorrect compressed texture size");
        vkCmdCopyBufferToImage(cmd, stage.buffer, tex.image, dstLayout, levels, copies.data());
        barrier(cmd, tex, dstLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, transfer, shaderStages,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0, levels);
    } else {
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = {w, h, 1};
        vkCmdCopyBufferToImage(cmd, stage.buffer, tex.image, dstLayout, 1, &copy);
        for (uint32_t i = 0; i < levels; ++i) {
            barrier(cmd, tex, dstLayout, srcLayout, transfer, transfer, VK_ACCESS_TRANSFER_WRITE_BIT,
                    VK_ACCESS_TRANSFER_READ_BIT, i);
            if (i + 1 < levels) {
                VkImageBlit region{};
                region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1};
                region.srcOffsets[1] = {int(w), int(h), 1};
                w = std::max(1u, w / 2);
                h = std::max(1u, h / 2);
                region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i + 1, 0, 1};
                region.dstOffsets[1] = {int(w), int(h), 1};
                vkCmdBlitImage(cmd, tex.image, srcLayout, tex.image, dstLayout, 1, &region, VK_FILTER_LINEAR);
            }
        }
        barrier(cmd, tex, srcLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, transfer, shaderStages,
                VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, 0,
                levels);
    }
    VK_TRY(vkEndCommandBuffer(cmd));
    VkSubmitInfo sub{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    sub.commandBufferCount = 1;
    sub.pCommandBuffers = &cmd;
    VK_TRY(vkQueueSubmit(queue, 1, &sub, VK_NULL_HANDLE));
    VK_TRY(vkQueueWaitIdle(queue));
    destroy(stage);
    VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sampler.magFilter = sampler.minFilter = VK_FILTER_LINEAR;
    sampler.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sampler.addressModeU = sampler.addressModeV = sampler.addressModeW =
        VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (binding >= 6 && binding <= 8)
        sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    if (binding == 11)
        sampler.addressModeU = sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.maxLod = float(levels - 1);
    if (anisotropic && (binding == 2 || binding == 5 || binding == 14 || binding == 15)) {
        sampler.anisotropyEnable = true;
        sampler.maxAnisotropy = std::min(8.f, properties.limits.maxSamplerAnisotropy);
    }
    VK_TRY(vkCreateSampler(device, &sampler, nullptr, &samplers[binding - 1]));
}
// BC7 and BC5 both use one 16-byte block per 4x4 texels. The last
// precomputed level still contains at least one full block in both axes.

void Gpu::Impl::loadColor(const fs::path& assets, const std::string& name, int binding, uint32_t w,
                          uint32_t h) {
    bool linearData = binding == 28;
    auto rgba = assets / (name + ".rgba.bin");
    auto bc7 = assets / (name + ".bc7.bin");
    // A locally rebuilt raw map takes priority over a stale compressed copy.
    if (compressed && fs::exists(bc7) &&
        (!fs::exists(rgba) || fs::last_write_time(bc7) >= fs::last_write_time(rgba))) {
        auto pixels = readFile(bc7, mipBytes(w, h));
        upload(binding, pixels.data(), pixels.size(), w, h,
               linearData ? VK_FORMAT_BC7_UNORM_BLOCK : VK_FORMAT_BC7_SRGB_BLOCK);
    } else {
        ensure(fs::exists(rgba), fs::exists(bc7) ? "This map pack needs a GPU with BC texture support."
                                                 : "Missing " + rgba.string());
        auto pixels = readFile(rgba, size_t(w) * h * 4);
        upload(binding, pixels.data(), pixels.size(), w, h,
               linearData ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_R8G8B8A8_SRGB);
    }
}
void Gpu::Impl::setup(Terrain terrain, const fs::path& assets) {
    auto height = terrain.heights, detail = terrain.detail;
    streaming = terrain.pages != nullptr;
    upload(6, terrain.planet.data(), terrain.planet.size_bytes(), demWidth, demWidth / 2,
           VK_FORMAT_R16_UNORM);
    loadColor(assets, "planet", 7, planetWidth, planetWidth / 2);
    {
        auto cloud = readFile(assets / "planet.clouds.bin", demWidth * demWidth / 2);
        upload(8, cloud.data(), cloud.size(), demWidth, demWidth / 2, VK_FORMAT_R8_UNORM);
    }
    { // Array layers use tile-local UVs. Bilinear sampling is independent
        // of which worker finished first, even on an arbitrary cache hit.
        auto atlas = [&](VkFormat format) {
            const int side = streaming ? tileWidth : 1;
            return image(side, side, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1,
                         streaming ? capacity : 2);
        };
        textures[8] = atlas(VK_FORMAT_R16_UNORM);
        textures[9] = atlas(VK_FORMAT_R8G8B8A8_SRGB);
        VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        info.magFilter = info.minFilter = VK_FILTER_LINEAR;
        info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        for (int k : {8, 9})
            VK_TRY(vkCreateSampler(device, &info, nullptr, &samplers[k]));
    }
    if (!height.empty()) {
        upload(1, height.data(), height.size_bytes(), resolution, resolution, VK_FORMAT_R16_UNORM);
        loadColor(assets, "alps", 2, resolution, resolution);
    }
    if (!detail.empty()) {
        upload(4, detail.data(), detail.size_bytes(), resolution, resolution, VK_FORMAT_R16_UNORM);
        loadColor(assets, "swiss", 5, resolution, resolution);
    }
    auto font = readFile(assets / "hud.r8", hudAtlasWidth * hudAtlasHeight);
    upload(3, font.data(), font.size(), hudAtlasWidth, hudAtlasHeight, VK_FORMAT_R8_UNORM);
    {
        auto relief = rockRelief();
        upload(11, relief.data(), relief.size(), reliefSide, reliefSide, VK_FORMAT_R8G8B8A8_UNORM);
    }
    auto indices = patchIndices();
    drawIndices = static_cast<uint32_t>(indices.size());
    index = buffer(indices.size() * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    std::memcpy(index.map, indices.data(), indices.size() * sizeof(uint16_t));

    prepareDistrict(terrain, assets);
    if (forests)
        loadColor(assets, "foliage", 28, 2048, 2048);
    constexpr auto imageType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    constexpr auto storageType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    constexpr auto textureType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
    constexpr auto samplerType = VK_DESCRIPTOR_TYPE_SAMPLER;
    constexpr auto uboType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;

    std::array<VkDescriptorSetLayoutBinding, descriptorCount> bindings{};
    for (uint32_t i = 0; i < descriptorCount; ++i) {
        auto& b = bindings[i];
        b.binding = i;
        b.descriptorCount = 1;
        if (i == shadowBinding)
            b.pImmutableSamplers = &samplers[shadowBinding - 1];
        // Share the two city samplers. MoltenVK exposes sixteen fragment
        // samplers even though it supports many more sampled images.
        if (i == 0 || i == 12 || i == 32)
            b.descriptorType = uboType;
        else if ((i >= objectsBinding && i <= indirectBinding) || i == 30)
            b.descriptorType = storageType;
        else if ((i >= 13 && i <= 17) || i == 25 || i == 29 || i == 31)
            b.descriptorType = textureType;
        else if (i == 26 || i == 27)
            b.descriptorType = samplerType;
        else
            b.descriptorType = imageType;
        b.stageFlags = b.descriptorType == storageType ? 0 : VK_SHADER_STAGE_FRAGMENT_BIT;
        if (i == 0 || i == 1 || i == 4 || i == 6 || i == 9 || i == 12 || i == 13 || i == 26)
            b.stageFlags |= VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
        if (i >= 20 && i <= 23)
            b.stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
        if (i == 19 || i == 20 || i == 23 || i == 24 || i == 30)
            b.stageFlags |= VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = descriptorCount;
    li.pBindings = bindings.data();
    VK_TRY(vkCreateDescriptorSetLayout(device, &li, nullptr, &layout));
    VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pi.setLayoutCount = 1;
    pi.pSetLayouts = &layout;
    VkPushConstantRange range{VK_SHADER_STAGE_COMPUTE_BIT, 0, 16};
    pi.pPushConstantRanges = &range;
    pi.pushConstantRangeCount = 1;
    VK_TRY(vkCreatePipelineLayout(device, &pi, nullptr, &pipelineLayout));
    VkDescriptorPoolSize sizes[] = {{uboType, 4 * inFlight},
                                    {imageType, 17 * inFlight},
                                    {storageType, 7 * inFlight},
                                    {textureType, 8 * inFlight},
                                    {samplerType, 2 * inFlight}};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 2 * inFlight;
    dpi.poolSizeCount = uint32_t(std::size(sizes));
    dpi.pPoolSizes = sizes;
    VK_TRY(vkCreateDescriptorPool(device, &dpi, nullptr, &descriptors));
    for (auto& s : slots) {
        s.uniforms = buffer(sizeof(Frame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        uint32_t side = hasCity || table.maxTrees ? shadowSize : 1;
        s.shadow = image(side, side, shadowFormat,
                         VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        auto mirror = hasCity ? mirrorExtent : VkExtent2D{1, 1};
        s.reflection = image(mirror.width, mirror.height, mirrorFormat,
                             VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        if (hasCity)
            s.mirrorDepth =
                image(mirror.width, mirror.height, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        auto outSize = sizeof(Commands) + size_t(table.capacity) * 8;
        ensure(outSize <= properties.limits.maxStorageBufferRange,
               "District exceeds device instance buffer limit");
        s.output = buffer(outSize,
                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                              VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                              VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          true);
        s.counters = buffer(sizeof(Commands), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        auto scratch = sizeof(uint32_t) * std::max(1u, table.maskWords + table.maxTrees);
        ensure(scratch <= properties.limits.maxStorageBufferRange, "Visibility bitset exceeds device limit");
        s.visibility =
            buffer(scratch, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        if (traffic)
            s.vehicles = buffer(vehicleLimit * sizeof(Vehicle), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        s.pages = buffer(sizeof(PageTable), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        std::memset(s.pages.map, 0, sizeof(PageTable));
        if (streaming)
            s.staging = buffer(uploadLimit * tileBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        s.patch = buffer(maxPatches * sizeof(Patch), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        s.overlay = buffer(hudCapacity * sizeof(HudVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = descriptors;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;
        VK_TRY(vkAllocateDescriptorSets(device, &ai, &s.bindings));
        VkDescriptorBufferInfo bi{s.uniforms.buffer, 0, sizeof(Frame)};
        VkDescriptorBufferInfo pageInfo{s.pages.buffer, 0, sizeof(PageTable)};
        VkDescriptorBufferInfo aerialInfo{atlasIndex.buffer, 0, atlasIndexBytes};
        VkDescriptorImageInfo images[descriptorCount - 1]{};
        VkDescriptorBufferInfo buffers[descriptorCount - objectsBinding]{};
        VkWriteDescriptorSet write[descriptorCount]{};
        for (unsigned i = 0; i < descriptorCount; ++i) {
            write[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write[i].dstSet = s.bindings;
            write[i].dstBinding = i;
            write[i].descriptorCount = 1;
            write[i].descriptorType = bindings[i].descriptorType;
            if (i == 0)
                write[i].pBufferInfo = &bi;
            else if (i == 12)
                write[i].pBufferInfo = &pageInfo;
            else if (i == 32)
                write[i].pBufferInfo = &aerialInfo;
            else if ((i >= objectsBinding && i <= indirectBinding) || i == 30) {
                auto& b = i == 30                ? s.visibility
                          : i == indirectBinding ? s.output
                                                 : sources[i - objectsBinding];
                auto& info = buffers[i - objectsBinding];
                info = {b.buffer, 0, VK_WHOLE_SIZE};
                write[i].pBufferInfo = &info;
            } else if (i == 26 || i == 27) {
                images[i - 1].sampler = samplers[hasCity ? i - 14 : 5];
                write[i].pImageInfo = &images[i - 1];
            } else if (i == 29) {
                images[i - 1] = {VK_NULL_HANDLE, s.reflection.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                write[i].pImageInfo = &images[i - 1];
            } else if (i == shadowBinding) {
                images[i - 1] = {samplers[i - 1], s.shadow.view,
                                 VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
                write[i].pImageInfo = &images[i - 1];
            } else {
                unsigned t = i - 1;
                if (i >= 13 && i <= 25 && !hasCity)
                    t = 5;
                if (i == 28 && !textures[t].view)
                    t = 10;
                if (i == 31 && !textures[t].view)
                    t = 6;
                if ((i == 4 || i == 5) && detail.empty())
                    t = i - 4;
                if (t < 2 && height.empty())
                    t += 5;
                images[i - 1] = {samplers[t], textures[t].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                write[i].pImageInfo = &images[i - 1];
            }
        }
        vkUpdateDescriptorSets(device, descriptorCount, write, 0, nullptr);
    }
    if (temporal)
        initTemporal();
}

// One bounded batch per frame. Staging storage and the page table belong to
// the current fence slot. The previous frame may still be reading the atlas.
void Gpu::Impl::stream(Slot& s, const TileSet* tiles) {
    ensure(streaming == (tiles != nullptr), "Incorrect streaming state");
    const auto pending = tiles ? tiles->uploads() : std::span<const TileUpload>{};
    if (tiles)
        std::memcpy(s.pages.map, tiles->pages().data(), sizeof(PageTable));
    if (atlasReady && pending.empty())
        return;
    constexpr auto shader = shaderStages;
    constexpr auto transfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
    constexpr auto read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr auto dst = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    for (int k = 0; k < 2; ++k) {
        auto& atlas = textures[8 + k];
        const auto src = atlasReady ? read : VK_IMAGE_LAYOUT_UNDEFINED;
        barrier(s.cmd, atlas, src, pending.empty() ? read : dst,
                atlasReady ? shader : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, pending.empty() ? shader : transfer,
                atlasReady ? VK_ACCESS_SHADER_READ_BIT : 0,
                pending.empty() ? VK_ACCESS_SHADER_READ_BIT : VK_ACCESS_TRANSFER_WRITE_BIT);
        if (pending.empty())
            continue;
        std::array<VkBufferImageCopy, uploadLimit> regions{};
        for (size_t i = 0; i < pending.size(); ++i) {
            auto [index, p] = pending[i];
            auto& copy = regions[i];
            copy.bufferOffset = i * tileBytes + (k ? 2 * tilePixels : 0);
            auto* mapped = static_cast<uint8_t*>(s.staging.map) + copy.bufferOffset;
            if (k)
                std::memcpy(mapped, p->rgba.data(), 4 * tilePixels);
            else
                std::memcpy(mapped, p->heights.data(), 2 * tilePixels);
            copy.imageExtent = {tileWidth, tileWidth, 1};
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, uint32_t(index), 1};
        }
        vkCmdCopyBufferToImage(s.cmd, s.staging.buffer, atlas.image, dst, uint32_t(pending.size()),
                               regions.data());
        barrier(s.cmd, atlas, dst, read, transfer, shader, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT);
    }
    atlasReady = true;
}

Buffer Gpu::Impl::staticBuffer(const void* data, size_t bytes, VkBufferUsageFlags usage) {
    if (!bytes)
        return buffer(16, usage);
    // Keep immutable geometry in device-local memory even on a discrete
    // GPU. Only the startup transfer ever traverses the host interconnect.
    Buffer dst = buffer(bytes, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
    Buffer stage = buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(stage.map, data, bytes);
    VkCommandBuffer cmd = slots.front().cmd;
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(cmd, &begin));
    VkBufferCopy copy{0, 0, bytes};
    vkCmdCopyBuffer(cmd, stage.buffer, dst.buffer, 1, &copy);
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    mb.dstAccessMask =
        VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         shaderStages | VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, 0, 1, &mb, 0, nullptr, 0,
                         nullptr);
    VK_TRY(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    VK_TRY(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
    VK_TRY(vkQueueWaitIdle(queue));
    destroy(stage);
    return dst;
}
} // namespace frog
