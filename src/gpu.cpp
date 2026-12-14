#include "gpu_internal.hpp"
#include <string_view>

namespace frog {
namespace {
VKAPI_ATTR VkBool32 VKAPI_CALL reportValidation(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                                                VkDebugUtilsMessageTypeFlagsEXT,
                                                const VkDebugUtilsMessengerCallbackDataEXT* event,
                                                void* context) {
    if (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
        static_cast<std::atomic<unsigned>*>(context)->fetch_add(1, std::memory_order_relaxed);
    std::fprintf(stderr, "Vulkan validation: %s\n", event->pMessage);
    return VK_FALSE;
}
void writeCapture(const fs::path& path, Size size, VkFormat fmt, void* pixels) {
    if (!path.parent_path().empty())
        fs::create_directories(path.parent_path());
    auto format = fmt == VK_FORMAT_B8G8R8A8_SRGB ? SDL_PIXELFORMAT_BGRA32 : SDL_PIXELFORMAT_RGBA32;
    auto* surface =
        SDL_CreateSurfaceFrom(int(size.width), int(size.height), format, pixels, int(size.width * 4));
    ensure(surface != nullptr, SDL_GetError());
    const auto encoded = path.u8string();
    const char* out = reinterpret_cast<const char*>(encoded.c_str());
    const bool written = SDL_SavePNG(surface, out);
    SDL_DestroySurface(surface);
    ensure(written, "Screenshot failed: " + std::string(SDL_GetError()));
    std::printf("Saved %s (%ux%u)\n", out, size.width, size.height);
}
} // namespace

std::vector<uint16_t> loadHeights(const fs::path& data, const std::string& id) {
    auto path = data / (id + ".h16.bin");
    if (!fs::exists(path))
        throw std::runtime_error("Missing terrain in " + data.string() + ". Run uv run tools/" + id +
                                 ".py first.");
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    std::vector<uint16_t> values(id == "planet" ? demWidth * demWidth / 2 : resolution * resolution);
    const auto bytes = std::streamsize(values.size() * sizeof(uint16_t));
    if (input.tellg() != bytes || !input.seekg(0).read(reinterpret_cast<char*>(values.data()), bytes))
        throw std::runtime_error("Invalid height map. Rebuild with tools/" + id + ".py.");
    return values;
}

void Gpu::Impl::init(SDL_Window* window, bool validation, unsigned msaa) {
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
    std::vector<const char*> instanceExtensions;
    if (window) {
        uint32_t count = 0;
        auto names = SDL_Vulkan_GetInstanceExtensions(&count);
        ensure(names != nullptr, SDL_GetError());
        instanceExtensions.assign(names, names + count);
    }
    if (validation)
        instanceExtensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
#ifdef __APPLE__
    // Make a second Vulkan driver available for developer testing when the
    // SDK portability ICD is selected. The packaged app selects KosmicKrisp.
    constexpr auto portability = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME;
    uint32_t count = 0;
    VK_TRY(vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr));
    std::vector<VkExtensionProperties> extensions(count);
    VK_TRY(vkEnumerateInstanceExtensionProperties(nullptr, &count, extensions.data()));
    if (std::any_of(extensions.begin(), extensions.end(),
                    [&](const auto& e) { return !std::strcmp(e.extensionName, portability); })) {
        if (std::none_of(instanceExtensions.begin(), instanceExtensions.end(),
                         [&](const char* e) { return !std::strcmp(e, portability); }))
            instanceExtensions.push_back(portability);
        info.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
#endif
    info.enabledExtensionCount = uint32_t(instanceExtensions.size());
    info.ppEnabledExtensionNames = instanceExtensions.data();
    VK_TRY(vkCreateInstance(&info, nullptr, &instance));
    if (validation) {
        VkDebugUtilsMessengerCreateInfoEXT debug{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
        debug.messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT;
        debug.messageType =
            VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        debug.pfnUserCallback = reportValidation;
        debug.pUserData = &errors;
        auto create = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"));
        ensure(create != nullptr, "Missing Vulkan debug utilities");
        VK_TRY(create(instance, &debug, nullptr, &messenger));
    }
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
        VkPhysicalDeviceShaderDemoteToHelperInvocationFeatures demote{
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DEMOTE_TO_HELPER_INVOCATION_FEATURES};
        dynamic.pNext = &demote;
        features.pNext = &dynamic;
        vkGetPhysicalDeviceFeatures2(gpu, &features);
        if (!dynamic.dynamicRendering || !demote.shaderDemoteToHelperInvocation ||
            prop.limits.maxComputeWorkGroupInvocations < 256 ||
            prop.limits.maxComputeWorkGroupSize[0] < 256 ||
            prop.limits.maxPerStageDescriptorStorageBuffers < 6)
            continue;
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, nullptr);
        std::vector<VkQueueFamilyProperties> families(n);
        vkGetPhysicalDeviceQueueFamilyProperties(gpu, &n, families.data());
        for (uint32_t k = 0; k < n; ++k) {
            if (!(families[k].queueFlags & VK_QUEUE_GRAPHICS_BIT) ||
                !(families[k].queueFlags & VK_QUEUE_COMPUTE_BIT))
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
                compressed = features.features.textureCompressionBC;
            }
            break;
        }
    }
    ensure(physical != VK_NULL_HANDLE, "No Vulkan 1.3 device with dynamic rendering. Check VK_DRIVER_FILES.");
    VkPhysicalDeviceDriverProperties driver{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES};
    VkPhysicalDeviceProperties2 devProps{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2};
    devProps.pNext = &driver;
    vkGetPhysicalDeviceProperties2(physical, &devProps);
    // A shadow map covers a short, linear height range. Its 16-bit steps
    // stay well below the receiver bias even in the Alpine chart.
    VkFormatProperties3 depth{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_3};
    VkFormatProperties2 caps{VK_STRUCTURE_TYPE_FORMAT_PROPERTIES_2, &depth};
    vkGetPhysicalDeviceFormatProperties2(physical, VK_FORMAT_D16_UNORM, &caps);
    constexpr VkFormatFeatureFlags2 shadowFeatures = VK_FORMAT_FEATURE_2_DEPTH_STENCIL_ATTACHMENT_BIT |
                                                     VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_BIT |
                                                     VK_FORMAT_FEATURE_2_SAMPLED_IMAGE_DEPTH_COMPARISON_BIT;
    if ((depth.optimalTilingFeatures & shadowFeatures) == shadowFeatures)
        shadowFormat = VK_FORMAT_D16_UNORM;
    std::printf("GPU: %s, %s, Vulkan %u.%u.%u, timestamps %u bits\n", properties.deviceName,
                driver.driverName, VK_API_VERSION_MAJOR(properties.apiVersion),
                VK_API_VERSION_MINOR(properties.apiVersion), VK_API_VERSION_PATCH(properties.apiVersion),
                timestampBits);
    // KosmicKrisp 1.4.363 on M5 Pro advertises MSAA, but a multisample
    // scene can reset the GPU at resolve. Keep the HDR path on this ICD.
    // Captures replay the frozen pose at the requested sample count.
    if (msaa > 1 && std::string_view(driver.driverName) == "KosmicKrisp") {
        std::printf("MSAA unavailable on KosmicKrisp. Using temporal resolve and "
                    "%u subpixel samples per captured frame.\n", msaa);
        msaa = 0;
    }
    temporal = msaa == 0;
    auto supported =
        properties.limits.framebufferColorSampleCounts & properties.limits.framebufferDepthSampleCounts;
    for (auto count : {VK_SAMPLE_COUNT_8_BIT, VK_SAMPLE_COUNT_4_BIT, VK_SAMPLE_COUNT_2_BIT})
        if (unsigned(count) <= msaa && (supported & count)) {
            samples = count;
            break;
        }
    std::printf("Raster samples: %u%s\n", unsigned(samples), temporal ? " plus temporal resolve" : "");
    float priority = 1.f;
    VkDeviceQueueCreateInfo q{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    q.queueFamilyIndex = family;
    q.queueCount = 1;
    q.pQueuePriorities = &priority;
    VkPhysicalDeviceDynamicRenderingFeatures dynamic{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES};
    dynamic.dynamicRendering = true;
    // Vulkan 1.3 SPIR-V compiles foliage alpha tests to OpDemoteToHelperInvocation.
    VkPhysicalDeviceShaderDemoteToHelperInvocationFeatures demote{
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DEMOTE_TO_HELPER_INVOCATION_FEATURES};
    demote.shaderDemoteToHelperInvocation = true;
    dynamic.pNext = &demote;
    VkPhysicalDeviceFeatures features{};
    features.samplerAnisotropy = anisotropic;
    features.textureCompressionBC = compressed;
    VkDeviceCreateInfo dev{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    dev.pNext = &dynamic;
    dev.pEnabledFeatures = &features;
    dev.queueCreateInfoCount = 1;
    dev.pQueueCreateInfos = &q;
    std::vector<const char*> deviceExtensions;
    if (surface)
        deviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
#ifdef __APPLE__
    VK_TRY(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, nullptr));
    extensions.resize(count);
    VK_TRY(vkEnumerateDeviceExtensionProperties(physical, nullptr, &count, extensions.data()));
    constexpr auto subset = "VK_KHR_portability_subset";
    if (std::any_of(extensions.begin(), extensions.end(),
                    [&](const auto& e) { return !std::strcmp(e.extensionName, subset); }))
        deviceExtensions.push_back(subset);
#endif
    dev.enabledExtensionCount = uint32_t(deviceExtensions.size());
    dev.ppEnabledExtensionNames = deviceExtensions.data();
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
            query.queryCount = profile ? unsigned(End)+1 : 2;
            VK_TRY(vkCreateQueryPool(device, &query, nullptr, &s.query));
        }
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
        constexpr auto transient = VK_IMAGE_USAGE_TRANSIENT_ATTACHMENT_BIT;
        constexpr auto sampled = VK_IMAGE_USAGE_SAMPLED_BIT;
        weatherTargets(s);
        s.depth = image(extentPx.width, extentPx.height, depthFormat,
                        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | (temporal ? sampled : transient), 1, 1,
                        samples);
        if (temporal) {
            auto flags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | sampled;
            s.scene = image(extentPx.width, extentPx.height, historyFormat, flags);
            s.history = image(extentPx.width, extentPx.height, historyFormat, flags);
            auto lens = reduce4(extentPx.width, extentPx.height);
            auto halo = reduce4(lens.width, lens.height);
            s.lens = image(lens.width, lens.height, historyFormat, flags);
            s.halo = image(halo.width, halo.height, historyFormat, flags);
            s.meter = image(1, 1, historyFormat, flags);
        }
        if (samples != VK_SAMPLE_COUNT_1_BIT)
            s.multisample = image(extentPx.width, extentPx.height, colorFormat,
                                  VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | transient, 1, 1, samples);
        if (!surface)
            s.offscreen = image(size.width, size.height, colorFormat,
                                VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
    }
    bindCloudHistory();
    if (temporal)
        bindTemporal();
    if (previousFormat != colorFormat || !pipelines[0])
        loadPipelines();
    dirty = false;
}
void Gpu::Impl::freeTargets() {
    for (auto& s : slots) {
        destroy(s.clouds);
        destroy(s.weatherLight);
        destroy(s.scene);
        destroy(s.history);
        destroy(s.lens);
        destroy(s.halo);
        destroy(s.meter);
        destroy(s.multisample);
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

Gpu::Impl::~Impl() {
    if (device) {
        vkDeviceWaitIdle(device);
        freeTargets();
        for (auto pipeline : pipelines)
            vkDestroyPipeline(device, pipeline, nullptr);
        vkDestroyPipelineLayout(device, airLayout, nullptr);
        vkDestroyDescriptorSetLayout(device, airSetLayout, nullptr);
        vkDestroyPipelineLayout(device, postLayout, nullptr);
        vkDestroyDescriptorSetLayout(device, postSetLayout, nullptr);
        vkDestroySampler(device, linear, nullptr);
        vkDestroySampler(device, nearest, nullptr);
        vkDestroyPipelineLayout(device, pipelineLayout, nullptr);
        vkDestroyDescriptorPool(device, descriptors, nullptr);
        vkDestroyDescriptorSetLayout(device, layout, nullptr);
        for (auto& s : slots) {
            destroy(s.shadow);
            vkDestroyImageView(device, s.mirrorTarget, nullptr);
            destroy(s.reflection);
            destroy(s.mirrorDepth);
            destroy(s.output);
            destroy(s.visibility);
            destroy(s.counters);
            destroy(s.vehicles);
            destroy(s.patch);
            destroy(s.uniforms);
            destroy(s.lightning);
            destroy(s.overlay);
            destroy(s.pages);
            destroy(s.surveys);
            destroy(s.staging);
            destroy(s.deckInstances);
            destroy(s.quayInstances);
            destroy(s.nightInstances);
            destroy(s.bankInstances);
            destroy(s.pedestrianInstances);
            destroy(s.facadeInstances);
            destroy(s.streetLighting);
            destroy(s.spectrum);
            destroy(s.sea);
            destroy(s.cityStaging);
            destroy(s.cityMap);
            vkDestroySemaphore(device, s.acquired, nullptr);
            vkDestroyFence(device, s.fence, nullptr);
            vkDestroyQueryPool(device, s.query, nullptr);
        }
        destroy(index);
        destroy(atlasIndex);
        destroy(citySurface);
        destroy(signTable);
        for (auto& src : sources)
            destroy(src);
        destroy(lampVertices);
        destroy(sightLamps);
        destroy(sightVertices);destroy(sightIndices);
        destroy(monumentVertices);
        destroy(monumentIndices);
        for (auto& t : textures)
            destroy(t);
        for (auto s : samplers)
            vkDestroySampler(device, s, nullptr);
        vkDestroyCommandPool(device, pool, nullptr);
        vkDestroyDevice(device, nullptr);
    }
    if (surface)
        SDL_Vulkan_DestroySurface(instance, surface, nullptr);
    if (messenger) {
        auto release = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
            vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"));
        release(instance, messenger, nullptr);
    }
    if (instance)
        vkDestroyInstance(instance, nullptr);
}
Gpu::Gpu(SDL_Window* window, Size size, Terrain terrain, const fs::path& data, const fs::path& shaders,
         bool vsync, bool validation, unsigned msaa, bool traffic, bool trees, bool pick,CityStream* cities)
    : p(std::make_unique<Impl>()) {
    if ((window || pick) && !terrain.bay.empty())
        p->picker = std::make_unique<CityPicker>();
    p->vsync = vsync;
    p->moving = traffic;
    p->cities=cities;
    p->forests = trees && (fs::exists(data / "foliage.rgba.bin") || fs::exists(data / "foliage.bc7.bin"));
    p->profile=SDL_getenv("FROG_GPU_PROFILE")!=nullptr;
    p->init(window, validation, msaa);
    p->shaderDir = shaders;
    p->setup(terrain, data);
    p->makeTargets(size);
    std::printf("Target: %ux%u | Allocated %.1f MiB\n", p->extentPx.width, p->extentPx.height, memoryMiB());
}
Gpu::~Gpu() = default;
const ObjectLayer* Gpu::objectLayer() const {
    return p->picker.get();
}
bool Gpu::temporalEnabled() const {
    return p->temporal;
}
void Gpu::restartHistory() {
    p->historyFrames = 0;
}
void Gpu::resize(Size s) {
    p->makeTargets(s);
}
Size Gpu::size() const {
    return p->extentPx;
}
double Gpu::memoryMiB() const {
    return double(p->allocated) / (1024 * 1024);
}
SceneStats Gpu::objects() const {
    return p->stats;
}
SceneStats Gpu::peaks() const {
    return p->peaks;
}
void Gpu::reload() {
    p->loadPipelines();
}
std::vector<double> Gpu::idle() {
    VK_TRY(vkDeviceWaitIdle(p->device));
    ensure(p->errors.load(std::memory_order_relaxed) == 0, "Vulkan validation failed");
    // Drain the two in-flight query pools at benchmark boundaries. Otherwise
    // warmup measurements replace the last frames in short benchmark runs.
    std::vector<double> pending;
    for (unsigned i = 0; i < inFlight; i++) {
        auto& slot = p->slots[(p->current + i) % inFlight];
        p->readCounters(slot);
        double t = p->timing(slot);
        if (t > 0)
            pending.push_back(t);
    }
    if (p->profile && p->samplesTimed) {
        const char* labels[]={"waves","uploads","clouds","cull","shadows","mirrors","scene","temporal","lens+present"};
        static_assert(std::size(labels)==Impl::End);
        std::printf("GPU means over %llu frames (ms)",static_cast<unsigned long long>(p->samplesTimed));
        double group=0.;
        for(unsigned i=0; i<Impl::End; ++i) {
            std::printf("%s%s",i>0 && p->joined[i-1]?"+":" ",labels[i]);
            group+=p->times[i];
            if (!p->joined[i]){
                std::printf(" %.3f",group/double(p->samplesTimed));
                group=0.;
            }
        }
        std::printf("\n");
        p->samplesTimed=0;
        p->times={};
        p->joined={};
    }
    return pending;
}

double Gpu::Impl::timing(Slot& slot) {
    if (!slot.measured || !slot.query)
        return -1;
    uint64_t stamps[End+1]{};
    const uint32_t last = profile ? unsigned(End) : 1;
    VkResult rc = vkGetQueryPoolResults(device, slot.query, 0, last+1, sizeof(stamps), stamps, sizeof(uint64_t),
                                        VK_QUERY_RESULT_64_BIT);
    if (rc == VK_NOT_READY)
        return -1;
    check(rc, "Reading GPU timestamps");
    slot.measured = false;
    const uint64_t mask = UINT64_MAX >> (64 - timestampBits);
    const double scale=properties.limits.timestampPeriod * 1e-6;
    if (profile) {
        // Some Metal translation layers timestamp only the end of a
        // render pass. Join duplicate/missing boundaries with the next
        // measurable interval; never interpret a missing value as wrap.
        const uint64_t total=(stamps[last]-stamps[0]) & mask;
        uint64_t prior=0;
        for(unsigned i=0; i<End; ++i) {
            uint64_t tick=(stamps[i+1]-stamps[0]) & mask;
            if(i+1<End && (tick<=prior || tick>total)) {
                joined[i]=true;
                continue;
            }
            times[i]+=double(tick-prior)*scale;
            prior=tick;
        }
        ++samplesTimed;
    }
    return double((stamps[last] - stamps[0]) & mask) * scale;
}

// Offscreen warm-up uses the same two fence-protected staging slots. A
// pending transfer needs no shadow map, geometry or atmospheric pass.
void Gpu::preload(const TileSet* tiles) {
    auto& g=*p;
    ensure(!g.surface,"Cannot preload a presented frame");
    auto& s=g.slots[g.current];
    VK_TRY(vkWaitForFences(g.device,1,&s.fence,true,UINT64_MAX));
    g.readCounters(s);
    s.measured=false;
    VK_TRY(vkResetFences(g.device,1,&s.fence));
    VK_TRY(vkResetCommandBuffer(s.cmd,0));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    begin.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_TRY(vkBeginCommandBuffer(s.cmd,&begin));
    g.stream(s,tiles);
    g.streamCities(s);
    VK_TRY(vkEndCommandBuffer(s.cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount=1;
    submit.pCommandBuffers=&s.cmd;
    VK_TRY(vkQueueSubmit(g.queue,1,&submit,s.fence));
    g.current=(g.current+1)%inFlight;
}

DrawTime Gpu::draw(const Frame& frame, std::span<const Patch> patches, std::span<const HudVertex> hud,
                   const fs::path& capture, const TileSet* tiles, std::ostream* raw) {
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
    g.readCounters(s);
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
    Frame uniforms = frame;
    g.locateCities(uniforms);
    if (g.surfaceData.airfields) {
        g.runways = g.surfaceData.airfields->view(geographic(frame.camera));
        auto* target = static_cast<uint8_t*>(s.pages.map) + sizeof(PageTable) + sizeof(LightTable);
        std::memcpy(target, &g.runways, sizeof(RunwayTable));
    }
    const bool bay = uniforms.site.w == 1;
    const auto& area = g.scene(uniforms).region[unsigned(uniforms.site.w)];
    const bool casters = bay ? g.hasCity : area.trees || area.buildings;
    const auto& limits = g.properties.limits;
    bool closeMap = shadowAtlas::supported(limits.maxViewportDimensions[0], limits.maxViewportDimensions[1],
                                           limits.viewportBoundsRange[0], limits.viewportBoundsRange[1]);
    float datum = 0;
    if (casters && (!bay || closeMap) && frame.eye.y <= 5500)
        datum = float(g.surfaceData.surface(geographic(frame.camera)));
    frameShadow(uniforms, casters, datum, closeMap);
    // Swiss relief has its own direct horizon probes. The streamed
    // cascades run only where terrain pages and local sky are available.
    float elevation=uniforms.celestial.z>0 ? uniforms.moon.y : uniforms.sun.y;
    bool alpine=uniforms.grid.w>0.f && std::max(std::abs(uniforms.eye.x),std::abs(uniforms.eye.z))<49000.f;
    if (frame.shadow.w > 0 && tiles && uniforms.stream.y > 0.f && !bay && !alpine && elevation > -.01f &&
        uniforms.eye.y < 26000.f)
        uniforms.season.w=float(1.-smooth(18000.,26000.,uniforms.eye.y));
    if (g.temporal) {
        reproject(uniforms, g.previous, g.historyFrames++);
        g.previous = frame;
    }
    unsigned strokeSegments = 0;
    if (uniforms.lightning.w > .0001f) {
        auto* stroke = static_cast<LightningSegment*>(s.lightning.map);
        strokeSegments = lightningPath(uniforms,{stroke,maxLightningSegments});
    }
    std::memcpy(s.uniforms.map, &uniforms, sizeof(Frame));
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
        vkCmdResetQueryPool(cmd, s.query, 0, g.profile ? unsigned(Impl::End)+1 : 2);
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, s.query, 0);
    }
    g.updateOcean(s, uniforms);
    g.mark(s, Impl::Waves);
    // The terrain lighting sweep reads the freshly uploaded heights.
    g.stream(s, tiles);
    g.streamCities(s);
    g.mark(s, Impl::Atlas);
    g.atmosphere(s, uniforms);
    g.mark(s, Impl::SkyLight);
    g.selectDistrict(s, uniforms);
    g.mark(s, Impl::Reflections);
    constexpr auto colorStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    constexpr auto colorLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    constexpr auto depthLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    barrier(cmd, g.temporal ? s.scene : target, VK_IMAGE_LAYOUT_UNDEFINED, colorLayout, colorStage,
            colorStage, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    barrier(cmd, s.depth, VK_IMAGE_LAYOUT_UNDEFINED, depthLayout, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
            VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, 0,
            VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT);
    VkRenderingAttachmentInfo color{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    color.imageView = g.temporal ? s.scene.view : target.view;
    color.imageLayout = colorLayout;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    if (g.samples != VK_SAMPLE_COUNT_1_BIT) {
        barrier(cmd, s.multisample, VK_IMAGE_LAYOUT_UNDEFINED, colorLayout, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                colorStage, 0, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
        color.imageView = s.multisample.view;
        color.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        color.resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;
        color.resolveImageLayout = colorLayout;
        color.resolveImageView = target.view;
    }
    VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
    depth.imageView = s.depth.view;
    depth.imageLayout = depthLayout;
    depth.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depth.clearValue.depthStencil = {0.f, 0};
    depth.storeOp = g.temporal ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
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
    g.renderDistrict(s, uniforms, false);
    vkCmdBindPipeline(cmd, graphics, g.pipelines[1]);
    vkCmdBindVertexBuffers(cmd, 0, 1, &s.patch.buffer, &zero);
    vkCmdBindIndexBuffer(cmd, g.index.buffer, 0, VK_INDEX_TYPE_UINT16);
    vkCmdDrawIndexed(cmd, g.drawIndices, uint32_t(patches.size()), 0, 0, 0);
    if (uniforms.world.w == 0 && uniforms.surfaceOrigin.w >= 0 && uniforms.eye.y < maxRelief+65) {
        double floor = (!bay && (area.trees || area.buildings) && frame.eye.y <= 5500)
                       ? datum : g.surfaceData.surface(geographic(frame.camera));
        if (uniforms.eye.y - floor < 65 && g.forests) {
            vkCmdBindPipeline(cmd, graphics, g.pipelines[Grass]);
            vkCmdDraw(cmd, 12, 3 * 128 * 128, 0, 0);
        }
    }
    // The sky triangle is at reversed depth zero. Only integrate the atmosphere
    // where the opaque terrain left the depth buffer clear.
    vkCmdBindPipeline(cmd, graphics, g.pipelines[0]);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    // Emit windblown mist at compressed wave crests. The two populations
    // use nearby and distant world-space lattices with a smooth handoff.
    // Pacific swell breaks even with little local wind. Include the
    // western part of the coastal chart in the spray work list.
    bool pacific = uniforms.bay.w > 0 && uniforms.bay.x < -1700.f && uniforms.bay.x > -13000.f &&
                   std::abs(uniforms.bay.y) < 13000.f;
    bool gale = uniforms.wind.x * uniforms.wind.x + uniforms.wind.y * uniforms.wind.y > 100.f;
    if (uniforms.ocean.x > 0.f && uniforms.eye.y < 420.f && uniforms.world.w == 0 && (gale || pacific)) {
        vkCmdBindPipeline(cmd, graphics, g.pipelines[Spindrift]);
        vkCmdDraw(cmd, 6, 2*128*128, 0, 0);
    }
    g.renderVehicleBlend(s);
    g.renderLamps(s, uniforms, false);
    if (strokeSegments) {
        vkCmdBindPipeline(cmd, graphics, g.pipelines[Lightning]);
        vkCmdBindVertexBuffers(cmd, 0, 1, &s.lightning.buffer, &zero);
        vkCmdDraw(cmd, 6, strokeSegments, 0, 0);
    }
    // Alpha-blended, depth-tested streaks. Populations in the two
    // overlapping periodic volumes need no CPU particle simulation.
    if (uniforms.stream.w>0.f && uniforms.eye.y<uniforms.weather.y+450.f &&
        (uniforms.wind.z>0 || uniforms.advection.z>0)) {
        vkCmdBindPipeline(cmd,graphics,g.pipelines[Hydrometeors]);
        if(uniforms.wind.z>0)vkCmdDraw(cmd,6,24576,0,0);
        if(uniforms.advection.z>0)vkCmdDraw(cmd,6,24576,0,65536);
    }
    if (g.temporal)
        g.resolve(s, target);
    if (!hud.empty()) {
        vkCmdBindPipeline(cmd, graphics, g.pipelines[2]);
        vkCmdBindVertexBuffers(cmd, 0, 1, &s.overlay.buffer, &zero);
        vkCmdDraw(cmd, uint32_t(hud.size()), 1, 0, 0);
    }
    vkCmdEndRendering(cmd);
    if (s.hasCounts) {
        VkBufferCopy copy{0, 0, sizeof(Commands)};
        vkCmdCopyBuffer(cmd, s.output.buffer, s.counters.buffer, 1, &copy);
    }
    if (s.query) {
        if(!g.temporal) {
            g.mark(s,Impl::Scene);
            g.mark(s,Impl::Temporal);
        }
        vkCmdWriteTimestamp(cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,s.query,g.profile ? unsigned(Impl::End) : 1);
    }

    const bool shot = (!capture.empty() || raw) && g.canCapture;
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
        if (raw) {
            ensure(!g.surface && g.colorFormat == VK_FORMAT_B8G8R8A8_SRGB,
                   "BGRA capture requires offscreen rendering");
            raw->write(static_cast<const char*>(g.readback.map), std::streamsize(w) * h * 4);
            ensure(bool(*raw), "Writing raw frames failed");
        } else
            writeCapture(capture, g.extentPx, g.colorFormat, g.readback.map);
    }
    g.current = (g.current + 1) % inFlight;
    time.drawn = true;
    return time;
}
} // namespace frog
