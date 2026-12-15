#include "gpu_internal.hpp"
#include "shop_signs.hpp"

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
    vi.viewType = img.depth > 1 ? VK_IMAGE_VIEW_TYPE_3D : img.layers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange = {fmt == depthFormat || fmt == shadowFormat ? VK_IMAGE_ASPECT_DEPTH_BIT
                                                                     : VK_IMAGE_ASPECT_COLOR_BIT,
                           0, img.mips, 0, img.layers};
    VK_TRY(vkCreateImageView(device, &vi, nullptr, &img.view));
}
Image Gpu::Impl::image(uint32_t w, uint32_t h, VkFormat format, VkImageUsageFlags usage, uint32_t mips,
                       uint32_t layers, VkSampleCountFlagBits sampleCount, uint32_t depth) {
    Image img;
    img.mips = mips;
    img.layers = layers;
    img.depth = depth;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = depth>1 ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
    ci.extent = {w, h, depth};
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

// Level zero can come from a staging buffer or a colour attachment. All
// other levels are transient, including the previous frame's reflections.
void Gpu::Impl::filterMips(VkCommandBuffer cmd, const Image& tex, VkExtent2D size, VkImageLayout base,
                           VkPipelineStageFlags source, VkAccessFlags written) {
    constexpr auto src = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    constexpr auto dst = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto sampled = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr auto transfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
    if (tex.mips == 1) {
        barrier(cmd, tex, base, sampled, source, shaderStages, written, VK_ACCESS_SHADER_READ_BIT);
        return;
    }
    barrier(cmd, tex, base, src, source, transfer, written, VK_ACCESS_TRANSFER_READ_BIT);
    barrier(cmd, tex, VK_IMAGE_LAYOUT_UNDEFINED, dst, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, transfer, 0,
            VK_ACCESS_TRANSFER_WRITE_BIT, 1, tex.mips - 1);
    for (uint32_t i = 1; i < tex.mips; ++i) {
        VkImageBlit region{};
        region.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i - 1, 0, tex.layers};
        region.srcOffsets[1] = {int(size.width), int(size.height), 1};
        size = {std::max(1u, size.width / 2), std::max(1u, size.height / 2)};
        region.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, tex.layers};
        region.dstOffsets[1] = {int(size.width), int(size.height), 1};
        vkCmdBlitImage(cmd, tex.image, src, tex.image, dst, 1, &region, VK_FILTER_LINEAR);
        barrier(cmd, tex, dst, src, transfer, transfer, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_TRANSFER_READ_BIT, i);
    }
    barrier(cmd, tex, src, sampled, transfer, shaderStages, VK_ACCESS_TRANSFER_WRITE_BIT |
            VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, 0, tex.mips);
}

void Gpu::Impl::upload(int binding, const void* data, size_t bytes, uint32_t w, uint32_t h, VkFormat format, uint32_t layers) {
    auto& tex = textures[binding - 1];
    bool packed = format == VK_FORMAT_BC7_SRGB_BLOCK || format == VK_FORMAT_BC7_UNORM_BLOCK ||
                  format == VK_FORMAT_BC5_UNORM_BLOCK;
    uint32_t levels = (binding == 3 || binding == 25 || binding == 51 || binding == 54) ? 1u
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
              levels,layers);
    Buffer stage = buffer(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
    std::memcpy(stage.map, data, bytes);
    VkCommandBuffer cmd = slots.front().cmd;
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(cmd, &begin));
    constexpr auto dstLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    constexpr auto transfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
    barrier(cmd, tex, VK_IMAGE_LAYOUT_UNDEFINED, dstLayout, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, transfer, 0,
            VK_ACCESS_TRANSFER_WRITE_BIT, 0, packed ? levels : 1);
    if (packed) {
        std::vector<VkBufferImageCopy> copies(levels);
        size_t offset = 0;
        for (uint32_t i = 0; i < levels; i++) {
            copies[i].bufferOffset = offset;
            copies[i].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, i, 0, layers};
            copies[i].imageExtent = {w >> i, h >> i, 1};
            offset += size_t(w >> i) * (h >> i) * layers;
        }
        ensure(offset == bytes, "Incorrect compressed texture size");
        vkCmdCopyBufferToImage(cmd, stage.buffer, tex.image, dstLayout, levels, copies.data());
        barrier(cmd, tex, dstLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, transfer, shaderStages,
                VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0, levels);
    } else {
        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, layers};
        copy.imageExtent = {w, h, 1};
        vkCmdCopyBufferToImage(cmd, stage.buffer, tex.image, dstLayout, 1, &copy);
        filterMips(cmd, tex, {w, h}, dstLayout, transfer, VK_ACCESS_TRANSFER_WRITE_BIT);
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
    if (binding == 11 || binding==37)
        sampler.addressModeU = sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    if (binding==11)
        sampler.addressModeW=VK_SAMPLER_ADDRESS_MODE_REPEAT;
    sampler.maxLod = float(levels - 1);
    if (anisotropic && (binding == 2 || binding == 5 || binding == 14 || binding == 15 || binding==37)) {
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
        // The wide foliage pack adds four oblique views to each crown.
        if (linearData && fs::file_size(bc7) == mipBytes(2 * w, h))
            w *= 2;
        auto pixels = readFile(bc7, mipBytes(w, h));
        upload(binding, pixels.data(), pixels.size(), w, h,
               linearData ? VK_FORMAT_BC7_UNORM_BLOCK : VK_FORMAT_BC7_SRGB_BLOCK);
    } else {
        ensure(fs::exists(rgba), fs::exists(bc7) ? "This map pack needs a GPU with BC texture support."
                                                 : "Missing " + rgba.string());
        if (linearData && fs::file_size(rgba) == size_t(2 * w) * h * 4)
            w *= 2;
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
    // Adjacent pairs of sRGB colour/roughness and
    // linear tangent-space normals. A one-pixel fallback preserves the
    // procedural material path with small or uncompressed-only packs.
    auto scans = assets / "surface.bc7.bin";
    if (compressed && fs::exists(scans)) {
        const auto bytes = mipBytes(1024, 1024);
        unsigned layers = fs::file_size(scans) == 16 * bytes ? 16 : 32;
        auto pixels = readFile(scans, layers * bytes);
        upload(37, pixels.data(), pixels.size(), 1024, 1024, VK_FORMAT_BC7_UNORM_BLOCK, layers);
    } else {
        std::array<uint32_t, 2> neutral{};
        upload(37, neutral.data(), sizeof(neutral), 1, 1, VK_FORMAT_R8G8B8A8_UNORM, 2);
    }
    // Inward-facing HDR hemispheres for nearby shop windows. Both the
    // baked Bay and streamed cities retain procedural rooms without BC7.
    auto rooms = assets / "rooms.bc7.bin";
    if (compressed && fs::exists(rooms)) {
        constexpr unsigned layers = 36;
        auto pixels = readFile(rooms, layers * mipBytes(1024, 512));
        upload(56, pixels.data(), pixels.size(), 1024, 512, VK_FORMAT_BC7_UNORM_BLOCK, layers);
    } else {
        std::array<uint32_t, 2> empty{};
        upload(56, empty.data(), sizeof(empty), 1, 1, VK_FORMAT_R8G8B8A8_UNORM, 2);
    }
    // Annual reflectance and depth, then four seasonal residuals. The
    // shader falls back to the basemap when no measured chart is present.
    auto water = assets / "ocean.bc7.bin";
    if (compressed && fs::exists(water)) {
        auto pixels = readFile(water, 2 * mipBytes(4096, 2048));
        upload(57, pixels.data(), pixels.size(), 4096, 2048, VK_FORMAT_BC7_UNORM_BLOCK, 2);
    } else {
        std::array<uint32_t, 2> empty{};
        upload(57, empty.data(), sizeof(empty), 1, 1, VK_FORMAT_R8G8B8A8_UNORM, 2);
    }
    {
        auto cloud = readFile(assets / "planet.clouds.bin", demWidth * demWidth / 2);
        upload(8, cloud.data(), cloud.size(), demWidth, demWidth / 2, VK_FORMAT_R8_UNORM);
    }
    { // Array layers use tile-local UVs. Bilinear sampling is independent
        // of which worker finished first, even on an arbitrary cache hit.
        auto atlas = [&](VkFormat format, int width, int layers) {
            const int side = streaming ? width : 1;
            return image(side, side, format, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1,
                         streaming ? layers : 2);
        };
        textures[8] = atlas(VK_FORMAT_R16_UNORM, tileWidth, capacity);
        textures[9] = atlas(VK_FORMAT_R8G8B8A8_SRGB, tileWidth, reliefStart);
        textures[57] = atlas(VK_FORMAT_R16_UNORM, reliefWidth, reliefSlots);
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
    if (fs::exists(assets / "sky.rgba.bin")) {
        auto sky = readFile(assets / "sky.rgba.bin", 1024 * 1024 * 4);
        upload(54, sky.data(), sky.size(), 1024, 1024, VK_FORMAT_R8G8B8A8_UNORM);
    } else {
        constexpr uint32_t empty = 0;
        upload(54, &empty, sizeof(empty), 1, 1, VK_FORMAT_R8G8B8A8_UNORM);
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

    if (!terrain.bay.empty())
        bayStreets.load(assets / "bay.streets.bin");
    prepareDistrict(terrain, assets);
    prepareCities();
    signTable = buffer(sizeof(shopSigns), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
    std::memcpy(signTable.map, &shopSigns, sizeof(shopSigns));
    textures[41] = image(vaporSide,vaporSide,VK_FORMAT_R8G8B8A8_UNORM,
                         VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_STORAGE_BIT,1,1,VK_SAMPLE_COUNT_1_BIT,vaporSide);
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
        if (i == 0 || i == 12 || i == 32 || i == 34 || i == 50 || i == 59)
            b.descriptorType = uboType;
        else if ((i >= objectsBinding && i <= indirectBinding) || i == 30 || i==35 || i==36 || i==39)
            b.descriptorType = storageType;
        else if ((i >= 13 && i <= 17) || i == 25 || i == 29 || i == 31 || i==33 || i==37 || i==40 || i==42 || i==45 || i==47 || i==48 || i==49 || i>=51)
            b.descriptorType = textureType;
        else if (i == 26 || i == 27 || i == 41)
            b.descriptorType = samplerType;
        else if (i == 38 || i==43 || i==44 || i==46)
            b.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        else
            b.descriptorType = imageType;
        b.stageFlags = b.descriptorType == storageType && i<35 ? 0 : VK_SHADER_STAGE_FRAGMENT_BIT;
        if (i == 0 || i == 1 || i == 4 || i == 6 || i == 9 || i == 12 || i == 13 || i == 26 || i==34)
            b.stageFlags |= VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
        if (i==2 || i==5 || i==7 || i==10 || i==14 || i==16 || i==17 || i==30 || i==33 || i==35 || (i >= 20 && i <= 23))
            b.stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
        if (i == 10 || i == 19 || i == 20 || i == 23 || i == 24 || i == 30 || i == 33)
            b.stageFlags |= VK_SHADER_STAGE_COMPUTE_BIT;
        if(i==7 || i==11 || i==41 || i==42 || i==48 || i==52 || i==55)b.stageFlags |= VK_SHADER_STAGE_COMPUTE_BIT;
        if (i == 38 || i == 39 || i==43 || i==44 || i==46 || i==49)
            b.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        if (i == 53 || i == 58 || i == 59)
            b.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_COMPUTE_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        if (i == 40 || i == 41 || i == 51 || i == 52 || i == 55)
            b.stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;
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
    VkDescriptorPoolSize sizes[] = {{uboType, 7 * inFlight},
                                    {imageType, 23 * inFlight + 1},
                                    {storageType, 10 * inFlight},
                                    {textureType, 24 * inFlight},
                                    {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4 * inFlight + 1},
                                    {samplerType, 3 * inFlight}};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = 2 * inFlight + 1;
    dpi.poolSizeCount = uint32_t(std::size(sizes));
    dpi.pPoolSizes = sizes;
    VK_TRY(vkCreateDescriptorPool(device, &dpi, nullptr, &descriptors));
    for (auto& s : slots) {
        s.uniforms = buffer(sizeof(Frame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        s.lightning = buffer(maxLightningSegments * sizeof(LightningSegment),VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        s.spectrum = buffer(oceanSide * oceanSide * oceanBands * sizeof(Float4),
                            VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, true);
        s.sea = image(oceanSide, oceanSide, VK_FORMAT_R16G16B16A16_SFLOAT,
                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT, 1, 2 * oceanBands);
        uint32_t side = hasCity || cities || table.maxTrees ? shadowSize : 1;
        s.shadow = image(side, side, shadowFormat,
                         VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT);
        auto mirror = (hasCity || cities) ? mirrorExtent : VkExtent2D{1, 1};
        VkFormatProperties support;
        vkGetPhysicalDeviceFormatProperties(physical, mirrorFormat, &support);
        constexpr auto required = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                                  VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
        bool filtered = mirror.width > 1 && (support.optimalTilingFeatures & required) == required;
        VkImageUsageFlags flags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        if (filtered)
            flags |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        s.reflection = image(mirror.width, mirror.height, mirrorFormat, flags, filtered ? 6 : 1);
        // Rendering attaches a single level. The sampled view includes the entire chain.
        if (filtered) {
            VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
            view.image = s.reflection.image;
            view.viewType = VK_IMAGE_VIEW_TYPE_2D;
            view.format = mirrorFormat;
            view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            VK_TRY(vkCreateImageView(device, &view, nullptr, &s.mirrorTarget));
        }
        if (hasCity || cities)
            s.mirrorDepth =
                image(mirror.width, mirror.height, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        // Bound the output even for a pathological page full of one mesh bin.
        // Every building can select main, shadow and roof kits. Every crown can
        // occupy one of three detail lists and the depth list.
        constexpr uint32_t buildings=buildingSlots,trees=citySlots*maxVectorTrees;
        auto surveyed=table.draws[farTree].capacity+table.draws[farTree+1].capacity+
                      table.draws[farTree+2].capacity+table.draws[passBatches+farTree].capacity;
        uint32_t cityEntries=5*buildings+std::max(4*trees,surveyed);
        auto outSize = sizeof(Commands) + size_t(std::max(table.capacity,cities?cityEntries:0u))*8;
        ensure(outSize <= properties.limits.maxStorageBufferRange,
               "District exceeds device instance buffer limit");
        s.output = buffer(outSize,
                          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT |
                              VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT |
                              VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          true);
        s.counters = buffer(sizeof(Commands), VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        auto crowns=std::max(trees,table.maxTrees);
        auto cityScratch=buildings+crowns+26*((buildings+31)/32)+4*((crowns+31)/32);
        auto scratch = sizeof(uint32_t) * std::max(cities?cityScratch:1u, table.maskWords + table.maxTrees);
        ensure(scratch <= properties.limits.maxStorageBufferRange, "Visibility bitset exceeds device limit");
        s.visibility =
            buffer(scratch, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
        s.streetLighting=buffer(sizeof(StreetLightGrid), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
        if (!models.empty())
            s.vehicles = buffer(vehicleLimit * sizeof(Vehicle), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        s.pages = buffer(pageUniformBytes, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        std::memset(s.pages.map, 0, pageUniformBytes);
        s.surveys = buffer(sizeof(RegionalTable), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        std::memset(s.surveys.map, 0, sizeof(RegionalTable));
        if (streaming)
            s.staging = buffer(uploadLimit * uploadBytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
        s.patch = buffer(maxPatches * sizeof(Patch), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        s.overlay = buffer(hudCapacity * sizeof(HudVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = descriptors;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;
        VK_TRY(vkAllocateDescriptorSets(device, &ai, &s.bindings));
        VkDescriptorBufferInfo bi{s.uniforms.buffer, 0, sizeof(Frame)};
        VkDescriptorBufferInfo pageInfo{s.pages.buffer, 0, pageUniformBytes};
        VkDescriptorBufferInfo aerialInfo{atlasIndex.buffer, 0, atlasIndexBytes};
        VkDescriptorBufferInfo mapInfo{s.cityMap.buffer,0,sizeof(CityMap)};
        VkDescriptorBufferInfo lightInfo{s.streetLighting.buffer, 0, sizeof(StreetLightGrid)};
        VkDescriptorBufferInfo surfaceInfo{citySurface.buffer,0,VK_WHOLE_SIZE};
        VkDescriptorBufferInfo spectralInfo{s.spectrum.buffer,0,VK_WHOLE_SIZE};
        VkDescriptorImageInfo images[descriptorCount - 1]{};
        VkDescriptorBufferInfo buffers[descriptorCount - objectsBinding]{};
        VkWriteDescriptorSet write[descriptorCount]{};
        // Weather allocates the view-dependent bindings 44 through 49
        // separately, including when the window is resized.
        constexpr unsigned fixedBindings = 44;
        for (unsigned i = 0; i < fixedBindings; ++i) {
            write[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write[i].dstSet = s.bindings;
            write[i].dstBinding = i;
            write[i].descriptorCount = 1;
            write[i].descriptorType = bindings[i].descriptorType;
            if (i == 0)
                write[i].pBufferInfo = &bi;
            else if (i == 12)
                write[i].pBufferInfo = &pageInfo;
            else if(i==34) write[i].pBufferInfo=&mapInfo;
            else if(i==35) write[i].pBufferInfo=&surfaceInfo;
            else if(i==36) write[i].pBufferInfo=&lightInfo;
            else if(i==39) write[i].pBufferInfo=&spectralInfo;
            else if(i==43) {
                images[i-1] = {VK_NULL_HANDLE, textures[41].view, VK_IMAGE_LAYOUT_GENERAL};
                write[i].pImageInfo = &images[i-1];
            }
            else if(i==38 || i==40) {
                images[i-1] = {VK_NULL_HANDLE,s.sea.view,
                               i==38 ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                write[i].pImageInfo = &images[i-1];
            } else if(i==41) {
                images[i-1].sampler = samplers[10];
                write[i].pImageInfo = &images[i-1];
            }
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
        VkDescriptorBufferInfo signs{signTable.buffer, 0, sizeof(shopSigns)};
        auto& signWrite = write[fixedBindings];
        signWrite = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        signWrite.dstSet = s.bindings;
        signWrite.dstBinding = 50;
        signWrite.descriptorCount = 1;
        signWrite.descriptorType = uboType;
        signWrite.pBufferInfo = &signs;
        for (unsigned i = 51; i < 59; ++i) {
            auto& image = images[i - 1];
            image = {VK_NULL_HANDLE, textures[i - 1].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
            auto& entry = write[fixedBindings + 1 + (i - 51)];
            entry = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            entry.dstSet = s.bindings;
            entry.dstBinding = i;
            entry.descriptorCount = 1;
            entry.descriptorType = textureType;
            entry.pImageInfo = &image;
        }
        VkDescriptorBufferInfo surveys{s.surveys.buffer, 0, sizeof(RegionalTable)};
        auto& surveyWrite = write[fixedBindings + 1 + (59 - 51)];
        surveyWrite = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        surveyWrite.dstSet = s.bindings;
        surveyWrite.dstBinding = 59;
        surveyWrite.descriptorCount = 1;
        surveyWrite.descriptorType = uboType;
        surveyWrite.pBufferInfo = &surveys;
        vkUpdateDescriptorSets(device, fixedBindings + 1 + (descriptorCount - 51), write, 0, nullptr);
    }
    makeAtmosphereTables();
    if (temporal)
        initTemporal();
}

// One bounded batch per frame. Staging storage and the page table belong to
// the current fence slot. The previous frame may still be reading the atlas.
void Gpu::Impl::stream(Slot& s, const TileSet* tiles) {
    ensure(streaming == (tiles != nullptr), "Incorrect streaming state");
    const auto pending = tiles ? tiles->uploads() : std::span<const TileUpload>{};
    if (tiles) {
        std::memcpy(s.pages.map, tiles->pages().data(), sizeof(PageTable));
        std::memcpy(s.surveys.map, &tiles->surveys(), sizeof(RegionalTable));
    }
    if (atlasReady && pending.empty())
        return;
    constexpr auto shader = shaderStages;
    constexpr auto transfer = VK_PIPELINE_STAGE_TRANSFER_BIT;
    constexpr auto read = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    constexpr auto dst = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    for (int k : {8, 9, 57}) {
        auto& atlas = textures[k];
        std::array<VkBufferImageCopy, uploadLimit> regions{};
        uint32_t count = 0;
        for (size_t i = 0; i < pending.size(); ++i) {
            auto [index, p] = pending[i];
            bool dem = p->key.layer == TileLayer::Elevation;
            if ((k == 8 && p->key.layer != TileLayer::Base) || (k == 9 && dem) || (k == 57 && !dem))
                continue;
            auto& copy = regions[count++];
            copy.bufferOffset = i * uploadBytes + (k == 9 ? 2 * tilePixels : 0);
            auto* mapped = static_cast<uint8_t*>(s.staging.map) + copy.bufferOffset;
            if (k == 9)
                std::memcpy(mapped, p->rgba.data(), p->rgba.size());
            else
                std::memcpy(mapped, p->heights.data(), 2 * p->heights.size());
            uint32_t side = dem ? reliefWidth : tileWidth;
            copy.imageExtent = {side, side, 1};
            copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0,
                                     uint32_t(dem ? index - reliefStart : index), 1};
        }
        if (atlasReady && !count)
            continue;
        const auto src = atlasReady ? read : VK_IMAGE_LAYOUT_UNDEFINED;
        barrier(s.cmd, atlas, src, count ? dst : read,
                atlasReady ? shader : VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, count ? transfer : shader,
                atlasReady ? VK_ACCESS_SHADER_READ_BIT : 0,
                count ? VK_ACCESS_TRANSFER_WRITE_BIT : VK_ACCESS_SHADER_READ_BIT);
        if (!count)
            continue;
        vkCmdCopyBufferToImage(s.cmd, s.staging.buffer, atlas.image, dst, count, regions.data());
        barrier(s.cmd, atlas, dst, read, transfer, shader, VK_ACCESS_TRANSFER_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT);
    }
    atlasReady = true;
}

Buffer Gpu::Impl::staticBuffer(const void* data, size_t bytes, VkBufferUsageFlags usage,size_t extra) {
    if (!bytes)
        return buffer(std::max(size_t(16),extra), usage|VK_BUFFER_USAGE_TRANSFER_DST_BIT,true);
    // Keep immutable geometry in device-local memory even on a discrete
    // GPU. Only the startup transfer ever traverses the host interconnect.
    Buffer dst = buffer(bytes+extra, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT, true);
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
