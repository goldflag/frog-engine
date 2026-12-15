#pragma once

#include "gpu.hpp"
#include "relief.hpp"
#include "weather.hpp"
#include "district.hpp"
#include "city_stream.hpp"
#include "bay_streets.hpp"
#include "bay_mobility.hpp"
#include "picking.hpp"
#include "landmarks.hpp"
#include "traffic.hpp"
#include "street_life.hpp"
#include "street_lights.hpp"
#include "facade_details.hpp"
#include "quays.hpp"
#include "pedestrians.hpp"
#include "watercraft.hpp"
#include "ferries.hpp"
#include <vulkan/vulkan.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <algorithm>
#include <array>
#include <atomic>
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
namespace vkdetail {
using Clock = std::chrono::steady_clock;
namespace fs = std::filesystem;
inline constexpr int inFlight = 2;
enum RenderPass {
    Sky,
    Ground,
    Hud,
    City,
    Marks,
    Forest,
    Cars,
    MirrorLand,
    MirrorCity,
    MirrorMarks,
    MirrorBoats,
    MirrorForest,
    CityDepth,
    MarksDepth,
    ForestDepth,
    CarsDepth,
    Lamps,
    MirrorLamps,
    Decks,MirrorDecks,DecksDepth,
    Waterfront, MirrorWaterfront, WaterfrontDepth,
    Banks, MirrorBanks, BanksDepth,
    Facades, FacadesDepth,
    Walkers, WalkersDepth, FootShadow,
    Grass, VehicleBlend, Hydrometeors, Lightning, Spindrift,
    Resolve,
    Indirect,
    Lens,
    Halo,
    Meter,
    Present,
    Cull,
    Compact,
    SeaTransform, SeaSurface, SeedVapor, IntegrateClouds, ResolveClouds, CloudBeams, CloudLighting, SkyView, AtmosphereTable, ReliefLight, Uplift, AerialVolume,
    PipelineCount
};
inline constexpr auto shaderStages = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                                     VK_PIPELINE_STAGE_VERTEX_SHADER_BIT |
                                     VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
inline constexpr uint32_t descriptorCount = 60;
inline constexpr uint32_t weatherSide = 384;
inline constexpr uint32_t vaporSide = 128;
inline constexpr uint32_t oceanSide = 256, oceanBands = 4;
inline constexpr int cityMips = 6;
inline constexpr uint32_t atlasIndexBytes = 16 * 16 * sizeof(uint32_t);
inline constexpr VkFormat mirrorFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
inline constexpr VkExtent2D mirrorExtent{896, 512};
inline constexpr uint32_t shadowBinding = 18;
inline constexpr uint32_t objectsBinding = 19;
inline constexpr uint32_t indirectBinding = 24;
using Commands = std::array<Batch, passBatches * 2>;
struct Deck {
    Float4 ends,grade,kind;
};
struct Monument {
    Float4 bound;
    uint32_t first, count;
    float maxPixelMetres{};
};
inline constexpr int vehicleLimit = 4096;
inline constexpr VkFormat historyFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
inline constexpr VkExtent2D reduce4(uint32_t w, uint32_t h) {
    return {(w + 3) / 4, (h + 3) / 4};
}
inline constexpr VkFormat depthFormat = VK_FORMAT_D32_SFLOAT;
inline void check(VkResult rc, const char* action) {
    if (rc != VK_SUCCESS)
        throw std::runtime_error(std::string(action) + " failed (VkResult " + std::to_string(rc) + ")");
}
#define VK_TRY(expr) check((expr), #expr)
inline void ensure(bool pass, const std::string& reason) {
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
    uint32_t mips{1}, layers{1}, depth{1};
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
    Buffer uniforms, patch, overlay, pages, surveys, staging, lightning;
    Buffer cityMap, cityStaging,deckInstances,facadeInstances,streetLighting;
    Buffer quayInstances, bankInstances, pedestrianInstances, nightInstances;
    uint32_t nightCount{};
    uint32_t bankCount{};
    uint32_t decks{},facades{},quays{},quayLamps{};
    Image depth, offscreen, shadow, multisample, scene, history, lens, halo, meter;
    Image reflection, mirrorDepth, sea, clouds, weatherLight;
    VkImageView mirrorTarget{};
    Buffer spectrum;
    VkDescriptorSet post{};
    Buffer output, counters, vehicles, visibility;
    SceneStats direct;
    bool recorded{};
    bool shadowReady{}, hasCounts{};
};
struct SurfaceImage {
    Image color;
    VkSemaphore rendered{};
};

inline void barrier(VkCommandBuffer cmd, const Image& tex, VkImageLayout before, VkImageLayout after,
                    VkPipelineStageFlags src, VkPipelineStageFlags dst, VkAccessFlags from, VkAccessFlags to,
                    uint32_t first = 0, uint32_t count = 1) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = from;
    b.dstAccessMask = to;
    b.oldLayout = before;
    b.newLayout = after;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = tex.image;
    const VkImageAspectFlags aspect = (after == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL ||
                                       before == VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL ||
                                       after == VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL)
                                          ? VK_IMAGE_ASPECT_DEPTH_BIT
                                          : VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange = {aspect, first, count, 0, tex.layers};
    vkCmdPipelineBarrier(cmd, src, dst, 0, 0, nullptr, 0, nullptr, 1, &b);
}

inline size_t mipBytes(uint32_t w, uint32_t h) {
    size_t total = 0;
    for (; w >= 4 && h >= 4; w /= 2, h /= 2)
        total += size_t(w) * h;
    return total;
}
} // namespace vkdetail
using namespace vkdetail;

struct Gpu::Impl {
    fs::path shaderDir;
    VkInstance instance{};
    std::atomic<unsigned> errors{};
    VkDebugUtilsMessengerEXT messenger{};
    VkSurfaceKHR surface{};
    VkPhysicalDevice physical{};
    VkPhysicalDeviceProperties properties{};
    VkFormat shadowFormat{depthFormat};
    VkPhysicalDeviceMemoryProperties memory{};
    uint32_t family{}, timestampBits{};
    VkDevice device{};
    VkQueue queue{};
    VkCommandPool pool{};
    VkDescriptorSetLayout layout{};
    VkPipelineLayout pipelineLayout{};
    VkDescriptorPool descriptors{};
    VkDescriptorSetLayout airSetLayout{};
    VkPipelineLayout airLayout{};
    VkDescriptorSet airSet{};
    void makeAtmosphereTables();
    void generateAtmosphere(VkCommandBuffer);
    std::array<VkPipeline, PipelineCount> pipelines{};
    std::array<VkSampler, descriptorCount - 1> samplers{};
    std::array<Image, descriptorCount - 1> textures{};
    DrawTable table;
    DrawTable streamed;
    CityStream* cities{};
    CityMap cityMap{};
    RunwayTable runways{};
    std::array<uint32_t,4> cityBase{};
    uint32_t cityGroups{},surveyGroups{},distantGroups{};
    bool cityReady{};
    const DrawTable& scene(const Frame& f) const { return f.site.w == 4 ? streamed : table; }
    void prepareCities();
    void locateCities(Frame&);
    void streamCities(Slot&);
    void buildDecks(Slot&,const Frame&);
    std::array<Buffer, indirectBinding - objectsBinding> sources{};
    Buffer monumentVertices, monumentIndices, lampVertices, signTable;
    Buffer sightVertices,sightIndices,sightLamps;
    std::vector<Monument> sights;
    uint32_t lampCount{}, sightLampCount{};
    void renderLamps(Slot&, const Frame&, bool mirror);
    void renderVehicleBlend(Slot&);
    std::vector<Monument> monuments, models, overlays;
    std::unique_ptr<CityPicker> picker;
    std::unique_ptr<Traffic> traffic;
    Terrain surfaceData{};
    bool moving{true}, forests{true};
    FacadeDetails facadeDetails;
    std::vector<FacadePart> details;
    StreetLighting lighting;
    StreetLife streetLife;
    BayMobility bayMobility;
    Pedestrians pedestrians;
    PedestrianCounts walkers{};
    std::vector<Pedestrian> people;
    std::array<Monument,pedestrianModelCount> outfits{};
    uint32_t firstStreet{}, firstBoat{}, firstFerry{};
    std::vector<Vehicle> positions;
    std::vector<uint32_t> counts;
    void occupants(Slot&, const Frame&);
    bool compressed{}, hasCity{};
    void prepareDistrict(Terrain, const fs::path&);
    void selectDistrict(Slot&, const Frame&);
    void reflectDistrict(Slot&, const Frame&);
    void renderDistrict(Slot&, const Frame&, bool depth, bool mirror = false);
    void readCounters(Slot&);
    SceneStats stats, peaks;
    std::array<Slot, inFlight> slots{};
    Buffer index, readback, atlasIndex, citySurface;
    BayStreets bayStreets;
    uint32_t drawIndices{};
    VkSwapchainKHR chain{};
    std::vector<SurfaceImage> presentImages;
    bool temporal{}, historyReady{};
    uint32_t historyFrames{};
    Frame previous{};
    VkDescriptorSetLayout postSetLayout{};
    VkPipelineLayout postLayout{};
    VkSampler linear{}, nearest{};
    void initTemporal();
    void bindTemporal();
    void resolve(Slot&, Image&);
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    VkFormat colorFormat = VK_FORMAT_B8G8R8A8_SRGB;
    Size extentPx{};
    bool vsync{}, anisotropic{}, dirty{}, canCapture{true};
    bool streaming{}, atlasReady{};
    unsigned current{};
    VkDeviceSize allocated{};
    ~Impl();
    void init(SDL_Window*, bool validation, unsigned msaa);
    bool noiseReady{}, weatherInitialized{};
    void weatherTargets(Slot&);
    void bindCloudHistory();
    void atmosphere(Slot&,const Frame&);
    void updateOcean(Slot&,const Frame&);
    void setup(Terrain, const fs::path& assets);
    void stream(Slot&, const TileSet*);
    void makeTargets(Size);
    void freeTargets();
    uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags wanted);
    Buffer buffer(VkDeviceSize bytes, VkBufferUsageFlags usage, bool local = false);
    Buffer staticBuffer(const void*, size_t bytes, VkBufferUsageFlags, size_t extra = 0);
    Image image(uint32_t w, uint32_t h, VkFormat, VkImageUsageFlags usage, uint32_t mips = 1,
                uint32_t layers = 1, VkSampleCountFlagBits sampleCount = VK_SAMPLE_COUNT_1_BIT, uint32_t depth=1);
    void makeView(Image& img, VkFormat fmt);
    void filterMips(VkCommandBuffer, const Image&, VkExtent2D, VkImageLayout base,
                    VkPipelineStageFlags source, VkAccessFlags written);
    void destroy(Buffer&);
    void destroy(Image&);
    void upload(int binding, const void* data, size_t bytes, uint32_t w, uint32_t h, VkFormat format,
                uint32_t layers = 1);
    void loadColor(const fs::path& assets, const std::string& name, int binding, uint32_t w, uint32_t h);
    void loadPipelines();
    VkPipeline makePipeline(int type);
    VkPipeline makeComputePipeline(const char* shader, VkPipelineLayout layout);
    // Extra timestamps are opt-in: recording counters between render
    // passes can itself serialize a tiled GPU.
    enum Phase { Begin, Waves, Atlas, SkyLight, Selection, Shadows, Reflections, Scene, Temporal, End };
    bool profile{};
    std::array<double, End> times{};
    std::array<bool, End> joined{};
    uint64_t samplesTimed{};
    void mark(Slot& s, Phase phase) {
        if (profile && s.query)
            vkCmdWriteTimestamp(s.cmd,VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,s.query,phase);
    }
    double timing(Slot&);
};
} // namespace frog
