#pragma once
#include "tiles.hpp"
#include "quays.hpp"
#include "city_landmarks.hpp"
#include "vector_tile.hpp"
#include "distant.hpp"
#include "night_map.hpp"

namespace frog {
// One tile is about 1.5–2.4 km wide in mid-latitude cities. Retain a few
// extra pages to avoid throwing out the back of the view on every turn.
inline constexpr uint32_t citySlots = 32, cityWanted = 28, cityZoom = 14;
inline constexpr uint32_t skylineZoom=cityZoom-1,skylineSlots=48,skylineWanted=40,
                          allCitySlots=citySlots+skylineSlots,
                          buildingSlots=citySlots*maxVectorBuildings+skylineSlots*distantLimit;
inline constexpr double cityCeiling = 24500.;
struct CityStatus {
    TileIoStats io;
    unsigned resident{}, matched{}, wanted{}, buildings{}, trees{},uploads{},backdrop{},blocks{};
    uint64_t loaded{}, evicted{};
    unsigned lights{}, lightsWanted{}, radiance{}, radianceWanted{};
};
struct CityUpload {
    unsigned index;
    const VectorTile* tile;
};
struct CityEntry {
    TileKey key{};
    std::unique_ptr<VectorTile> tile;
    std::vector<uint8_t> shore;
    std::array<uint32_t, passBatches> count{};
    uint64_t touched{};
    float fade{};
};
using WaterTable = std::array<LakeLevels,citySlots>;
using LakeColors = std::array<std::array<uint32_t,lakeSlots>,citySlots>;
struct alignas(16) CityMap {
    // Prefix counts of the three immutable charts in shared device buffers.
    std::array<uint32_t, 4> offsets{};
    std::array<Float4,allCitySlots> transform{};               // translation XZ, X scale, visibility
    std::array<std::array<uint32_t, 4>,allCitySlots> counts{}; // tile XY, buildings, trees
    std::array<Float4,skylineSlots> detail{};  // child visibility NW, NE, SW, SE
    std::array<uint32_t, 64> grid{};                         // 8x8 lookup, one-based slot
    std::array<uint32_t,4> geometry{}; // foundation and street offsets, street tree index range
    Float4 water{}; // MSL datum, enabled, suspended sediment tint, quay height
    std::array<Float4,maxSights> landmarks{}; // chart origin, datum and east scale
    WaterTable lakes{};
    Float4 reflection{}; // active plane in metres, lake flag, reserved
    LakeColors lakeColors{}; // median sRGB and square root of surface area in 6 m units
    Float4 apron{}; // eye in airport metres, east scale and apron level above sea
    // Index zero holds the ocean flag and the common limits of ground
    // coverage at this page's edges and corners. See city_pages.glsl.
    void groundBorders();
};
static_assert(sizeof(CityMap) == 16 * (5 + 2 * allCitySlots + skylineSlots + 16 + maxSights + citySlots*lakeSlots/2));
static_assert(sizeof(CityMap)<=16384);

std::vector<TileKey> selectCityTiles(const Camera&, bool bay, int zoom=cityZoom);
Geo tileLocation(const VectorTile&, Point);
void replaceLandmarks(VectorTile&);

class CityStream final : public ObjectLayer {
    Terrain terrain;
    mutable Quays banks;
    mutable WaterTable levels{};
    mutable LakeColors colors{};
    mutable uint64_t waterPages{}, waterElevation{};
    const WaterTable& waterTable() const;
    bool forests;
    VectorIO io;
    NightMap lights;
    VectorTile lightUpload;
    std::array<CityEntry,allCitySlots> slots;
    CityStatus state{};
    std::vector<TileKey> wanted;
    std::optional<CityUpload> pending;
    uint64_t frame{};
    double rescan{};
    float displayedTime{};
    int find(TileKey) const;
    bool covered(const Sight&) const;
    double lakeDatum(Geo, double distance) const;
    void request();

  public:
    CityStream(const std::filesystem::path& cache, bool online, const std::filesystem::path& seed,
               uint64_t budget, Terrain world, bool forests);
    void tick(const Camera&, double seconds, bool immediate = false, bool night = false);
    LightTable lightTable() const { return lights.table(); }
    uint32_t nightLights(const Frame& frame, std::span<Float4> dest) const {
        return lights.gather(frame, lights.table(), dest);
    }
    CityStatus stats() const;
    std::optional<CityUpload> upload() const { return pending; }
    void submitted() { pending.reset(); }
    void attach(const ObjectLayer* layer) { terrain.objects = layer; }
    const auto& entries() const { return slots; }
    Quays& waterfront() { return banks; }
    // Install a local tangent chart near the current eye. Only this tiny table
    // moves with the camera. Tile meshes never need rebasing or re-uploading.
    bool map(Frame&, CityMap&);
    double ground(Geo, double height, double distance) const override;
    std::optional<ObjectHit> intersect(Vec3, Vec3) const override;
};
} // namespace frog
