#include "gpu.hpp"
#include <vulkan/vulkan.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace frog {
namespace {
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;
constexpr int inFlight = 2;
constexpr int hudCapacity = 16384;
constexpr VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
void check(VkResult rc, const char* action) {
    if (rc != VK_SUCCESS)
        throw std::runtime_error(std::string(action) + " failed (VkResult " + std::to_string(rc) + ")");
}
#define VK_TRY(expr) check((expr), #expr)
void ensure(bool pass, const std::string& reason) {
    if (!pass)
        throw std::runtime_error(reason);
}

template <class T = uint8_t> std::vector<T> readFile(const fs::path& path, size_t expected = 0) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    ensure(bool(file), "Cannot open " + path.string());
    const auto bytes = static_cast<size_t>(file.tellg());
    ensure(bytes && bytes % sizeof(T) == 0 && (!expected || bytes == expected),
           "Wrong file size: " + path.string());
    std::vector<T> data(bytes / sizeof(T));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(data.data()), std::streamsize(bytes));
    ensure(bool(file), "Reading " + path.string() + " failed");
    return data;
}

struct Image {
    VkImage image{};
    VkDeviceMemory memory{};
    VkImageView view{};
    VkDeviceSize bytes{};
    uint32_t mips{1};
};
struct Buffer {
    VkBuffer buffer{};
    VkDeviceMemory memory{};
    VkDeviceSize bytes{};
    void* map{};
};
struct Slot {
    VkCommandBuffer cmd{};
    VkFence fence{};
    VkSemaphore acquired{};
    VkDescriptorSet bindings{};
    VkQueryPool query{};
    bool measured{};
    Buffer uniforms, patch, overlay;
    Image depth, offscreen;
};
struct SurfaceImage {
    Image color;
    VkSemaphore rendered{};
};

void barrier(VkCommandBuffer cmd, const Image& tex, VkImageLayout before, VkImageLayout after,
             VkPipelineStageFlags src, VkPipelineStageFlags dst, VkAccessFlags from, VkAccessFlags to,
             uint32_t first = 0, uint32_t count = 1) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = from;
    b.dstAccessMask = to;
    b.oldLayout = before;
    b.newLayout = after;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = tex.image;
    const VkImageAspectFlags aspect = after == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
                                          ? VK_IMAGE_ASPECT_DEPTH_BIT
                                          : VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange = {aspect, first, count, 0, 1};
    vkCmdPipelineBarrier(cmd, src, dst, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void writeCapture(const fs::path& path, Size size, VkFormat fmt, void* pixels) {
    if (!path.parent_path().empty())
        fs::create_directories(path.parent_path());
    auto format = fmt == VK_FORMAT_B8G8R8A8_SRGB ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32;
    auto* surface =
        SDL_CreateSurfaceFrom(int(size.width), int(size.height), format, pixels, int(size.width * 4));
    ensure(surface != nullptr, SDL_GetError());
    const bool written = SDL_SavePNG(surface, path.string().c_str());
    SDL_DestroySurface(surface);
    ensure(written, "Screenshot failed: " + std::string(SDL_GetError()));
    std::printf("Saved %s (%ux%u)\n", path.string().c_str(), size.width, size.height);
}
} // namespace

struct Gpu::Impl {
    fs::path shaderDir;
    VkInstance instance{};
    VkSurfaceKHR surface{};
    VkPhysicalDevice physical{};
    VkPhysicalDeviceProperties properties{};
    VkPhysicalDeviceMemoryProperties memory{};
    uint32_t family{}, timestampBits{};
    VkDevice device{};
    VkQueue queue{};
    VkCommandPool pool{};
    VkDescriptorSetLayout layout{};
    VkPipelineLayout pipelineLayout{};
    VkDescriptorPool descriptors{};
    std::array<VkPipeline, 3> pipelines{};
    std::array<VkSampler, 5> samplers{};
    std::array<Image, 5> textures{};
    std::array<Slot, inFlight> slots{};
    Buffer index, readback;
    uint32_t drawIndices{};
    VkSwapchainKHR chain{};
    std::vector<SurfaceImage> presentImages;
    VkFormat colorFormat = VK_FORMAT_B8G8R8A8_SRGB;
    Size extentPx{};
    bool vsync{}, anisotropic{}, dirty{}, canCapture{true};
    unsigned current{};
    VkDeviceSize allocated{};
    ~Impl();
    void init(SDL_Window*, bool validation);
    void setup(std::span<const uint16_t> height, std::span<const uint16_t> detail, const fs::path& assets);
    void makeTargets(Size);
    void freeTargets();
    uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags wanted);
    Buffer buffer(VkDeviceSize bytes, VkBufferUsageFlags usage);
    Image image(uint32_t w, uint32_t h, VkFormat, VkImageUsageFlags usage, uint32_t mips = 1);
    void makeView(Image& img, VkFormat fmt);
    void destroy(Buffer&);
    void destroy(Image&);
    void upload(int binding, const void* data, size_t bytes, uint32_t w, uint32_t h, VkFormat format);
    void loadPipelines();
    VkPipeline makePipeline(int type);
    double timing(Slot&);
};

void Gpu::Impl::init(SDL_Window* window, bool validation) {
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "Frog Engine";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    info.pApplicationInfo = &app;
    const char* validationLayer = "VK_LAYER_KHRONOS_validation";
    if (validation) {
        info.enabledLayerCount = 1;
        info.ppEnabledLayerNames = &validationLayer;
    }
    if (window) {
        info.ppEnabledExtensionNames = SDL_Vulkan_GetInstanceExtensions(&info.enabledExtensionCount);
        ensure(info.ppEnabledExtensionNames != nullptr, SDL_GetError());
    }
    VK_TRY(vkCreateInstance(&info, nullptr, &instance));
    if (window && !SDL_Vulkan_CreateSurface(window, instance, nullptr, &surface))
        throw std::runtime_error(SDL_GetError());

    uint32_t n = 0;
    VK_TRY(vkEnumeratePhysicalDevices(instance, &n, nullptr));
    std::vector<VkPhysicalDevice> devices(n);
    if (n)
        VK_TRY(vkEnumeratePhysicalDevices(instance, &n, devices.data()));
    int best = -1;
    for (auto gpu : devices) {
        VkPhysicalDeviceProperties prop;
        vkGetPhysicalDeviceProperties(gpu, &prop);
        if (prop.apiVersion < VK_API_VERSION_1_3)
            continue;
        VkPhysicalDeviceDynamicRenderingFeatures dynamic{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES};
        VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
        features.pNext = &dynamic;
        vkGetPhysicalDeviceFeatures2(gpu, &features);
        if (!dynamic.dynamicRendering)
            continue;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, families.data());
        for (uint32_t k = 0; k < n; ++k) {
            if (!(families[k].queueFlags & VK_QUEUE_GRAPHICS_BIT))
                continue;
            VkBool32 present = true;
            if (surface)
                VK_TRY(vkGetPhysicalDeviceSurfaceSupportKHR(gpu, k, surface, &present));
            if (!present)
                continue;
            int score = prop.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 2 : 1;
            if (score > best) {
                best = score;
                physical = gpu;
                properties = prop;
                family = k;
                timestampBits = families[k].timestampValidBits;
                anisotropic = features.features.samplerAnisotropy;
            }
            break;
        }
    }
    ensure(physical != VK_NULL_HANDLE, "No Vulkan 1.3 device with dynamic rendering. Check VK_DRIVER_FILES.");
    VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 devProps{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    devProps.pNext = &driver;
    vkGetPhysicalDeviceProperties2(physical, &devProps);
    std::printf("GPU: %s, %s, Vulkan %u.%u.%u, timestamps %u bits\n", properties.deviceName,
                driver.driverName, VK_API_VERSION_MAJOR(properties.apiVersion),
                VK_API_VERSION_MINOR(properties.apiVersion), VK_API_VERSION_PATCH(properties.apiVersion),
                timestampBits);
    float priority = 1.f;
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueFamilyIndex = family;
    q.queueCount = 1;
    q.pQueuePriorities = &priority;
    VkPhysicalDeviceDynamicRenderingFeatures dynamic{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES};
    dynamic.dynamicRendering = true;
    VkPhysicalDeviceFeatures features{};
    features.samplerAnisotropy = anisotropic;
    VkDeviceCreateInfo dev{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dev.pNext = &dynamic;
    dev.pEnabledFeatures = &features;
    dev.queueCreateInfoCount = 1;
    dev.pQueueCreateInfos = &q;
    const char* swapExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    if (surface) {
        dev.enabledExtensionCount = 1;
        dev.ppEnabledExtensionNames = &swapExtension;
    }
    VK_TRY(vkCreateDevice(physical, &dev, nullptr, &device));
    vkGetDeviceQueue(device, family, 0, &queue);
    vkGetPhysicalDeviceMemoryProperties(physical, &memory);

    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.queueFamilyIndex = family;
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    VK_TRY(vkCreateCommandPool(device, &pci, nullptr, &pool));
    for (auto& s : slots) {
        VkCommandBufferAllocateInfo ai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        ai.commandBufferCount = 1;
        ai.commandPool = pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        VK_TRY(vkAllocateCommandBuffers(device, &ai, &s.cmd));
        VkFenceCreateInfo fi{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fi.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        VK_TRY(vkCreateFence(device, &fi, nullptr, &s.fence));
        VkSemaphoreCreateInfo sem{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        if (surface)
            VK_TRY(vkCreateSemaphore(device, &sem, nullptr, &s.acquired));
        if (timestampBits) {
            VkQueryPoolCreateInfo query{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
            query.queryType = VK_QUERY_TYPE_TIMESTAMP;
            query.queryCount = 2;
            VK_TRY(vkCreateQueryPool(device, &query, nullptr, &s.query));
        }
    }
}

uint32_t Gpu::Impl::memoryType(uint32_t mask, VkMemoryPropertyFlags wanted) {
    for (uint32_t i = 0; i < memory.memoryTypeCount; ++i)
        if ((mask & (1u << i)) && (memory.memoryTypes[i].propertyFlags & wanted) == wanted)
            return i;
    throw std::runtime_error("GPU has no memory type with the required properties");
}
Buffer Gpu::Impl::buffer(VkDeviceSize bytes, VkBufferUsageFlags usage) {
    Buffer b;
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = bytes;
    ci.usage = usage;
    VK_TRY(vkCreateBuffer(device, &ci, nullptr, &b.buffer));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, b.buffer, &req);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = memoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                                            VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VK_TRY(vkAllocateMemory(device, &ai, nullptr, &b.memory));
    b.bytes = req.size;
    allocated += b.bytes;
    VK_TRY(vkBindBufferMemory(device, b.buffer, b.memory, 0));
    VK_TRY(vkMapMemory(device, b.memory, 0, bytes, 0, &b.map));
    return b;
}
void Gpu::Impl::makeView(Image& img, VkFormat fmt) {
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = img.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange = {fmt == depthFormat ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT, 0,
                           img.mips, 0, 1};
    VK_TRY(vkCreateImageView(device, &vi, nullptr, &img.view));
}
Image Gpu::Impl::image(uint32_t w, uint32_t h, VkFormat format, VkImageUsageFlags usage, uint32_t mips) {
    Image img;
    img.mips = mips;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.extent = {w, h, 1};
    ci.format = format;
    ci.mipLevels = mips;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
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
    uint32_t levels = binding == 3 ? 1u : std::bit_width(std::max(w, h));
    VkFormatProperties caps;
    vkGetPhysicalDeviceFormatProperties(physical, format, &caps);
    const VkFormatFeatureFlags mips = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT |
                                      VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    ensure(levels == 1 || (caps.optimalTilingFeatures & mips) == mips, "Missing filtered texture blits");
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
    barrier(cmd, tex, srcLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, transfer,
            VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
            VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, 0, levels);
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
    sampler.maxLod = float(levels - 1);
    if (anisotropic && (binding == 2 || binding == 5)) {
        sampler.anisotropyEnable = true;
        sampler.maxAnisotropy = std::min(8.f, properties.limits.maxSamplerAnisotropy);
    }
    VK_TRY(vkCreateSampler(device, &sampler, nullptr, &samplers[binding - 1]));
}
void Gpu::Impl::setup(std::span<const uint16_t> height, std::span<const uint16_t> detail,
                      const fs::path& assets) {
    upload(1, height.data(), height.size_bytes(), resolution, resolution, VK_FORMAT_R16_UNORM);
    {
        auto photo = readFile(assets / "alps.rgba.bin", resolution * resolution * 4);
        upload(2, photo.data(), photo.size(), resolution, resolution, VK_FORMAT_R8G8B8A8_SRGB);
    }
    if (!detail.empty()) {
        upload(4, detail.data(), detail.size_bytes(), resolution, resolution, VK_FORMAT_R16_UNORM);
        auto photo = readFile(assets / "swiss.rgba.bin", resolution * resolution * 4);
        upload(5, photo.data(), photo.size(), resolution, resolution, VK_FORMAT_R8G8B8A8_SRGB);
    }
    auto font = readFile(assets / "hud.r8", hudAtlasWidth * hudAtlasHeight);
    upload(3, font.data(), font.size(), hudAtlasWidth, hudAtlasHeight, VK_FORMAT_R8_UNORM);
    auto indices = patchIndices();
    drawIndices = static_cast<uint32_t>(indices.size());
    index = buffer(indices.size() * sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    std::memcpy(index.map, indices.data(), indices.size() * sizeof(uint16_t));

    constexpr auto imageType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    constexpr auto uboType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    const VkDescriptorSetLayoutBinding bindings[] = {
        {0, uboType, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, imageType, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, imageType, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {3, imageType, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {4, imageType, 1, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {5, imageType, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
    };
    VkDescriptorSetLayoutCreateInfo li{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    li.bindingCount = 6;
    li.pBindings = bindings;
    VK_TRY(vkCreateDescriptorSetLayout(device, &li, nullptr, &layout));
    VkPipelineLayoutCreateInfo pi{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pi.setLayoutCount = 1;
    pi.pSetLayouts = &layout;
    VK_TRY(vkCreatePipelineLayout(device, &pi, nullptr, &pipelineLayout));
    VkDescriptorPoolSize sizes[] = {{uboType, inFlight}, {imageType, 5 * inFlight}};
    VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dpi.maxSets = inFlight;
    dpi.poolSizeCount = 2;
    dpi.pPoolSizes = sizes;
    VK_TRY(vkCreateDescriptorPool(device, &dpi, nullptr, &descriptors));
    for (auto& s : slots) {
        s.uniforms = buffer(sizeof(Frame), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT);
        s.patch = buffer(maxPatches * sizeof(Patch), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        s.overlay = buffer(hudCapacity * sizeof(HudVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
        VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ai.descriptorPool = descriptors;
        ai.descriptorSetCount = 1;
        ai.pSetLayouts = &layout;
        VK_TRY(vkAllocateDescriptorSets(device, &ai, &s.bindings));
        VkDescriptorBufferInfo bi{s.uniforms.buffer, 0, sizeof(Frame)};
        VkDescriptorImageInfo images[5]{};
        VkWriteDescriptorSet write[6]{};
        for (unsigned i = 0; i < 6; ++i) {
            write[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
            write[i].dstSet = s.bindings;
            write[i].dstBinding = i;
            write[i].descriptorCount = 1;
            write[i].descriptorType = bindings[i].descriptorType;
            if (i) {
                const unsigned t = (i >= 4 && detail.empty()) ? i - 4 : i - 1;
                images[i - 1] = {samplers[t], textures[t].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                write[i].pImageInfo = &images[i - 1];
            } else
                write[i].pBufferInfo = &bi;
        }
        vkUpdateDescriptorSets(device, 6, write, 0, nullptr);
    }
}

void Gpu::Impl::makeTargets(Size size) {
    if (!size.width || !size.height)
        return;
    VK_TRY(vkDeviceWaitIdle(device));
    freeTargets();
    const auto previousFormat = colorFormat;
    extentPx = size;
    if (surface) {
        VkSurfaceCapabilitiesKHR caps;
        VK_TRY(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical, surface, &caps));
        uint32_t n = 0;
        VK_TRY(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &n, nullptr));
        std::vector<VkSurfaceFormatKHR> formats(n);
        VK_TRY(vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &n, formats.data()));
        auto fmt = std::find_if(formats.begin(), formats.end(), [](auto f) {
            return f.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR &&
                   (f.format == VK_FORMAT_B8G8R8A8_SRGB || f.format == VK_FORMAT_R8G8B8A8_SRGB);
        });
        ensure(fmt != formats.end(), "Display has no sRGB swapchain format");
        colorFormat = fmt->format;
        VkExtent2D e = caps.currentExtent;
        if (e.width == UINT32_MAX) {
            e.width = std::clamp(size.width, caps.minImageExtent.width, caps.maxImageExtent.width);
            e.height = std::clamp(size.height, caps.minImageExtent.height, caps.maxImageExtent.height);
        }
        extentPx = {e.width, e.height};
        VkSwapchainCreateInfoKHR ci{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
        ci.surface = surface;
        ci.imageFormat = colorFormat;
        ci.imageColorSpace = fmt->colorSpace;
        ci.minImageCount = std::max(3u, caps.minImageCount);
        if (caps.maxImageCount)
            ci.minImageCount = std::min(ci.minImageCount, caps.maxImageCount);
        ci.imageExtent = e;
        ci.imageArrayLayers = 1;
        ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
        canCapture = (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0;
        if (canCapture)
            ci.imageUsage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        ci.preTransform = caps.currentTransform;
        ci.compositeAlpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR)
                                ? VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR
                                : static_cast<VkCompositeAlphaFlagBitsKHR>(caps.supportedCompositeAlpha &
                                                                           -caps.supportedCompositeAlpha);
        ci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        ci.clipped = true;
        if (!vsync) {
            VK_TRY(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &n, nullptr));
            std::vector<VkPresentModeKHR> modes(n);
            VK_TRY(vkGetPhysicalDeviceSurfacePresentModesKHR(physical, surface, &n, modes.data()));
            for (auto mode : {VK_PRESENT_MODE_IMMEDIATE_KHR, VK_PRESENT_MODE_MAILBOX_KHR})
                if (std::find(modes.begin(), modes.end(), mode) != modes.end())
                    ci.presentMode = mode;
        }
        VK_TRY(vkCreateSwapchainKHR(device, &ci, nullptr, &chain));
        VK_TRY(vkGetSwapchainImagesKHR(device, chain, &n, nullptr));
        std::vector<VkImage> images(n);
        VK_TRY(vkGetSwapchainImagesKHR(device, chain, &n, images.data()));
        presentImages.resize(n);
        for (size_t i = 0; i < n; ++i) {
            auto& item = presentImages[i];
            item.color.image = images[i];
            makeView(item.color, colorFormat);
            VkSemaphoreCreateInfo si{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
            VK_TRY(vkCreateSemaphore(device, &si, nullptr, &item.rendered));
        }
    }
    for (auto& s : slots) {
        s.depth =
            image(extentPx.width, extentPx.height, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
        if (!surface)
            s.offscreen = image(size.width, size.height, colorFormat,
                                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    }
    if (previousFormat != colorFormat || !pipelines[0])
        loadPipelines();
    dirty = false;
}
void Gpu::Impl::freeTargets() {
    for (auto& s : slots) {
        destroy(s.depth);
        destroy(s.offscreen);
    }
    for (auto& item : presentImages) {
        destroy(item.color);
        vkDestroySemaphore(device, item.rendered, nullptr);
    }
    presentImages.clear();
    if (chain)
        vkDestroySwapchainKHR(device, chain, nullptr);
    chain = {};
    destroy(readback);
}

VkPipeline Gpu::Impl::makePipeline(int type) {
    const char* name[] = {"sky", "terrain", "hud"};
    const bool terrain = type == 1, hud = type == 2;
    auto base = shaderDir / name[type];
    const auto vs = readFile<uint32_t>(base.string() + ".vert.spv");
    const auto fsCode = readFile<uint32_t>(base.string() + ".frag.spv");
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < 2; ++i) {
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
    VkVertexInputBindingDescription binding{0, uint32_t(terrain ? sizeof(Patch) : sizeof(HudVertex)),
                                            terrain ? VK_VERTEX_INPUT_RATE_INSTANCE
                                                    : VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription attr[] = {
        {0, 0, terrain ? VK_FORMAT_R32G32B32A32_SFLOAT : VK_FORMAT_R32G32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(HudVertex, u)},
        {2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(HudVertex, r)}};
    VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    if (type) {
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = terrain ? 1 : 3;
        vi.pVertexAttributeDescriptions = attr;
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
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo depth{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    depth.depthTestEnable = !hud;
    depth.depthWriteEnable = terrain;
    depth.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;
    VkPipelineColorBlendAttachmentState color{};
    color.colorWriteMask = 0xf;
    color.blendEnable = hud;
    color.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    color.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    color.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    color.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.attachmentCount = 1;
    blend.pAttachments = &color;
    const VkDynamicState dynamicStates[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    dynamic.dynamicStateCount = 2;
    dynamic.pDynamicStates = dynamicStates;
    VkPipelineRenderingCreateInfo render{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    render.colorAttachmentCount = 1;
    render.pColorAttachmentFormats = &colorFormat;
    render.depthAttachmentFormat = depthFormat;
    VkGraphicsPipelineCreateInfo pi{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    pi.pNext = &render;
    pi.pStages = stages;
    pi.stageCount = 2;
    pi.pVertexInputState = &vi;
    pi.pInputAssemblyState = &assembly;
    pi.pViewportState = &vp;
    pi.pRasterizationState = &raster;
    pi.pMultisampleState = &ms;
    pi.pDepthStencilState = &depth;
    pi.pColorBlendState = &blend;
    pi.pDynamicState = &dynamic;
    pi.layout = pipelineLayout;
    VkPipeline result{};
    auto rc = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pi, nullptr, &result);
    for (auto& s : stages)
        vkDestroyShaderModule(device, s.module, nullptr);
    check(rc, name[type]);
    return result;
}

void Gpu::Impl::loadPipelines() {
    std::array<VkPipeline, 3> fresh{};
    try {
        for (int i = 0; i < 3; i++)
            fresh[i] = makePipeline(i);
    } catch (...) {
        for (auto pipeline : fresh)
            vkDestroyPipeline(device, pipeline, nullptr);
        throw;
    }
    VK_TRY(vkDeviceWaitIdle(device));
    for (auto p : pipelines)
        vkDestroyPipeline(device, p, nullptr);
    pipelines = fresh;
}

Gpu::Impl::~Impl() {
    if (device) {
        vkDeviceWaitIdle(device);
        freeTargets();
        for (auto pipeline : pipelines)
            vkDestroyPipeline(device, pipeline, nullptr);
        vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        vkDestroyDescriptorPool(device, descriptors, nullptr);
        vkDestroyDescriptorSetLayout(device, layout, nullptr);
        for (auto& s : slots) {
            destroy(s.patch);
            destroy(s.uniforms);
            destroy(s.overlay);
            vkDestroySemaphore(device, s.acquired, nullptr);
            vkDestroyFence(device, s.fence, nullptr);
            vkDestroyQueryPool(device, s.query, nullptr);
        }
        destroy(index);
        for (auto& t : textures)
            destroy(t);
        for (auto s : samplers)
            vkDestroySampler(device, s, nullptr);
        vkDestroyCommandPool(device, pool, nullptr);
        vkDestroyDevice(device, nullptr);
    }
    if (surface)
        SDL_Vulkan_DestroySurface(instance, surface, nullptr);
    if (instance)
        vkDestroyInstance(instance, nullptr);
}
Gpu::Gpu(SDL_Window* window, Size size, std::span<const uint16_t> heights, std::span<const uint16_t> detail,
         const fs::path& data, const fs::path& shaders, bool vsync, bool validation)
    : p(std::make_unique<Impl>()) {
    p->vsync = vsync;
    p->init(window, validation);
    p->shaderDir = shaders;
    p->setup(heights, detail, data);
    p->makeTargets(size);
    std::printf("Target: %ux%u | Allocated %.1f MiB\n", p->extentPx.width, p->extentPx.height, memoryMiB());
}
Gpu::~Gpu() = default;
void Gpu::resize(Size s) {
    p->makeTargets(s);
}
Size Gpu::size() const {
    return p->extentPx;
}
double Gpu::memoryMiB() const {
    return double(p->allocated) / (1024 * 1024);
}
void Gpu::reload() {
    p->loadPipelines();
}
std::vector<double> Gpu::idle() {
    VK_TRY(vkDeviceWaitIdle(p->device));
    // Drain the two in-flight query pools at benchmark boundaries. Otherwise
    // warmup measurements replace the last frames in short benchmark runs.
    std::vector<double> pending;
    for (auto& slot : p->slots) {
        double t = p->timing(slot);
        if (t > 0)
            pending.push_back(t);
    }
    return pending;
}

double Gpu::Impl::timing(Slot& slot) {
    if (!slot.measured || !slot.query)
        return -1;
    uint64_t stamps[2]{};
    VkResult rc = vkGetQueryPoolResults(device, slot.query, 0, 2, sizeof(stamps), stamps, sizeof(uint64_t),
                                        VK_QUERY_RESULT_64_BIT);
    if (rc == VK_NOT_READY)
        return -1;
    check(rc, "Reading GPU timestamps");
    slot.measured = false;
    const uint64_t mask = UINT64_MAX >> (64 - timestampBits);
    return double((stamps[1] - stamps[0]) & mask) * properties.limits.timestampPeriod * 1e-6;
}

DrawTime Gpu::draw(const Frame& frame, std::span<const Patch> patches, std::span<const HudVertex> hud,
                   const fs::path& capture) {
    DrawTime time;
    auto& g = *p;
    if (g.dirty) {
        g.makeTargets(g.extentPx);
        return time;
    }
    auto& s = g.slots[g.current];
    auto cmd = s.cmd;
    uint32_t idx = 0;
    const auto beginWait = Clock::now();
    VK_TRY(vkWaitForFences(g.device, 1, &s.fence, true, UINT64_MAX));
    time.gpuMs = g.timing(s);
    if (g.surface) {
        VkResult result =
            vkAcquireNextImageKHR(g.device, g.chain, UINT64_MAX, s.acquired, VK_NULL_HANDLE, &idx);
        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            g.dirty = true;
            return time;
        }
        if (result != VK_SUBOPTIMAL_KHR)
            check(result, "Acquire swapchain");
    }
    time.waitMs = std::chrono::duration<double, std::milli>(Clock::now() - beginWait).count();
    Image& target = g.surface ? g.presentImages[idx].color : s.offscreen;
    ensure(patches.size() <= maxPatches && hud.size() <= hudCapacity, "Geometry buffer exceeded");
    std::memcpy(s.uniforms.map, &frame, sizeof(Frame));
    if (!patches.empty())
        std::memcpy(s.patch.map, patches.data(), patches.size_bytes());
    if (!hud.empty())
        std::memcpy(s.overlay.map, hud.data(), hud.size_bytes());

    VK_TRY(vkResetFences(g.device, 1, &s.fence));
    VK_TRY(vkResetCommandBuffer(cmd, 0));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(cmd, &begin));
    if (s.query) {
        vkCmdResetQueryPool(cmd, s.query, 0, 2);
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, s.query, 0);
    }
    constexpr auto colorStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    constexpr auto colorLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    constexpr auto depthLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    barrier(cmd, target, VK_IMAGE_LAYOUT_UNDEFINED, colorLayout, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            colorStage, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    barrier(cmd, s.depth, VK_IMAGE_LAYOUT_UNDEFINED, depthLayout, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, 0,
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = target.view;
    color.imageLayout = colorLayout;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = s.depth.view;
    depth.imageLayout = depthLayout;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.clearValue.depthStencil = {0.f, 0};
    depth.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    const auto [w, h] = g.extentPx;
    VkRenderingInfo render{VK_STRUCTURE_TYPE_RENDERING_INFO};
    render.renderArea.extent = {w, h};
    render.layerCount = 1;
    render.colorAttachmentCount = 1;
    render.pColorAttachments = &color;
    render.pDepthAttachment = &depth;
    vkCmdBeginRendering(cmd, &render);
    VkViewport view{0, 0, float(w), float(h), 0, 1};
    vkCmdSetViewport(cmd, 0, 1, &view);
    vkCmdSetScissor(cmd, 0, 1, &render.renderArea);
    constexpr auto graphics = VK_PIPELINE_BIND_POINT_GRAPHICS;
    vkCmdBindDescriptorSets(cmd, graphics, g.pipelineLayout, 0, 1, &s.bindings, 0, nullptr);
    VkDeviceSize zero = 0;
    vkCmdBindPipeline(cmd, graphics, g.pipelines[1]);
    vkCmdBindVertexBuffers(cmd, 0, 1, &s.patch.buffer, &zero);
    vkCmdBindIndexBuffer(cmd, g.index.buffer, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(cmd, g.drawIndices, uint32_t(patches.size()), 0, 0, 0);
    // The sky triangle is at reversed depth zero. Only integrate the atmosphere
    // where the opaque terrain left the depth buffer clear.
    vkCmdBindPipeline(cmd, graphics, g.pipelines[0]);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    if (!hud.empty()) {
        vkCmdBindPipeline(cmd, graphics, g.pipelines[2]);
        vkCmdBindVertexBuffers(cmd, 0, 1, &s.overlay.buffer, &zero);
        vkCmdDraw(cmd, uint32_t(hud.size()), 1, 0, 0);
    }
    vkCmdEndRendering(cmd);
    if (s.query)
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, s.query, 1);

    const bool shot = !capture.empty() && g.canCapture;
    if (shot) {
        if (!g.readback.buffer)
            g.readback = g.buffer(VkDeviceSize(w) * h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT);
        barrier(cmd, target, colorLayout, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, colorStage,
                VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_TRANSFER_READ_BIT);
        VkBufferImageCopy region{};
        region.imageExtent = {w, h, 1};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        vkCmdCopyImageToBuffer(cmd, target.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, g.readback.buffer, 1,
                               &region);
    } else if (!capture.empty())
        std::fprintf(stderr, "Swapchain cannot be captured. Use --still.\n");
    if (g.surface)
        barrier(cmd, target, shot ? VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL : colorLayout,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, shot ? VK_PIPELINE_STAGE_TRANSFER_BIT : colorStage,
                VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                shot ? VK_ACCESS_TRANSFER_READ_BIT : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0);
    VK_TRY(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    VkPipelineStageFlags waitAt = colorStage;
    if (g.surface) {
        submit.waitSemaphoreCount = 1;
        submit.pWaitSemaphores = &s.acquired;
        submit.pWaitDstStageMask = &waitAt;
        submit.signalSemaphoreCount = 1;
        submit.pSignalSemaphores = &g.presentImages[idx].rendered;
    }
    VK_TRY(vkQueueSubmit(g.queue, 1, &submit, s.fence));
    s.measured = true;
    if (g.surface) {
        VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        present.waitSemaphoreCount = 1;
        present.pWaitSemaphores = submit.pSignalSemaphores;
        present.swapchainCount = 1;
        present.pSwapchains = &g.chain;
        present.pImageIndices = &idx;
        auto result = vkQueuePresentKHR(g.queue, &present);
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
            g.dirty = true;
        else
            check(result, "Present");
    }
    if (shot) {
        VK_TRY(vkWaitForFences(g.device, 1, &s.fence, true, UINT64_MAX));
        writeCapture(capture, g.extentPx, g.colorFormat, g.readback.map);
    }
    g.current = (g.current + 1) % inFlight;
    time.drawn = true;
    return time;
}
} // namespace frog
