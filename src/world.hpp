#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace frog {
constexpr double rad = 0.017453292519943295;
constexpr double radius = 6371000;
// Upper limit of the local atmosphere in metres. Matches skyCeiling in air_model.glsl.
constexpr float skyCeilingMetres = 96000.f;
constexpr double centerLat = 46.55, centerLon = 8;
constexpr double bayLat = 37.793, bayLon = -122.433;
constexpr double fujiLat = 35.361, fujiLon = 138.727;
constexpr double bayExtent = 24576.;
constexpr float extent = 128000;
constexpr int resolution = 4096;
constexpr int planetWidth = 8192, demWidth = 4096;
constexpr int patchSide = 64;
constexpr float detailExtent = 24576;
constexpr int levels = 14;
constexpr float finestStep = extent / resolution / 64;
constexpr float maxRelief = 9500;
constexpr int maxPatches = 64 + 48 * (levels - 1);
constexpr double maxAltitude = 44000000;
constexpr double descentSeconds = 32, traverseSeconds = 84;
constexpr int lastView = 16;

struct Vec3 {
    double x{}, y{}, z{};
    Vec3 operator+(Vec3 b) const { return {x + b.x, y + b.y, z + b.z}; }
    Vec3 operator-(Vec3 b) const { return {x - b.x, y - b.y, z - b.z}; }
    Vec3 operator*(double s) const { return {x * s, y * s, z * s}; }
};
double dot(Vec3 a, Vec3 b);
double length(Vec3 v);
Vec3 unit(Vec3 v);
double smooth(double a, double b, double x);

// Spherical ECEF metres. X points at Greenwich on the equator, Z at the north pole.
struct Geo {
    double lat{}, lon{}, alt{}; // degrees north, degrees east, metres above sea level
};
inline Vec3 bayChart(Geo at) {
    return {radius * std::cos(bayLat * rad) * (at.lon - bayLon) * rad, at.alt,
            radius * (bayLat - at.lat) * rad};
}
inline Geo fromBayChart(Vec3 point) {
    return {bayLat - point.z / (radius * rad), bayLon + point.x / (radius * std::cos(bayLat * rad) * rad),
            point.y};
}
struct Tangent {
    Vec3 east, up, south;
    Vec3 world(Vec3 local) const;
    Vec3 local(Vec3 world) const;
};
Tangent tangent(Geo at);
Vec3 position(double lat, double lon, double altitude);
Geo geographic(Vec3 ecef);
Vec3 chart(Geo at);
Vec3 fromChart(Vec3 point);
double elevation(std::span<const uint16_t> heights, double x, double z, double span = extent);
double globalHeight(std::span<const uint16_t> heights, Geo at);

struct HeightLayer {
    // Cached shoreline estimates follow new elevation pages and their fades.
    virtual uint64_t revision() const { return 0; }
    virtual int zoomAt(Geo) const { return 0; }
    // Encoded daylight colour at the requested point when local imagery
    // is detailed enough to sample the interior of a mapped water body.
    using Pixel = std::array<uint8_t, 3>;
    virtual std::optional<Pixel> waterSample(Geo) const { return std::nullopt; }
    virtual double sample(Geo at, double distance, double base) const = 0;
    // A local survey can refine either a streamed surface or a resident chart.
    virtual double refine(Geo, double, double base) const { return base; }
    virtual ~HeightLayer() = default;
};
struct ObjectHit {
    double distance{};
    uint64_t feature{}; // Stable 64-bit footprint key, zero for named meshes.
    std::string_view name;
};
struct ObjectLayer {
    virtual std::optional<ObjectHit> intersect(Vec3 eye, Vec3 direction) const = 0;
    // A resident river polygon can correct returns from a bridge deck or
    // roof in the underlying elevation model.
    virtual double ground(Geo, double height, double) const { return height; }
    virtual ~ObjectLayer() = default;
};
class Airfields;
struct Terrain {
    std::span<const uint16_t> heights{}, detail{}, planet{};
    const HeightLayer* pages{};
    std::span<const uint16_t> bay{};
    const ObjectLayer* objects{};
    std::span<const uint8_t> coast{};
    std::span<const uint16_t> survey{};
    const Airfields* airfields{};
    double surface(Geo at, double distance = 0) const;
};

struct Camera {
    Vec3 eye{position(centerLat, centerLon, 3550)};
    double yaw{}, pitch{}; // radians, yaw north to east, positive pitch up
    double fov = 58 * rad;
    Vec3 forward() const;
    Vec3 right() const;
    Vec3 up() const;
    Vec3 ray(double x, double y, double aspect) const;
    void aim(Vec3 target);
    void constrain(Terrain);
};

// One grabbed point in both flat and tilted maps. Coordinates run from
// -1 to +1 in each axis, with +y pointing down.
struct MapAnchor {
    std::optional<Geo> anchor;
    double x{}, y{}, aspect{1};
    void grab(const Camera&, Terrain, double x, double y, double aspect);
    void move(double x, double y, double aspect);
    double terrainChange(Terrain, const Camera&);
    void place(Camera&, double altitude) const;

  private:
    Geo origin{};
    double bearing{};
};

struct Orbit {
    Vec3 focus;
    double yaw, pitch, range, goal;
    std::optional<ObjectHit> object;
    static std::optional<Orbit> pick(const Camera&, Terrain, double x, double y, double aspect,
                                     bool includeObjects = true);
    void drag(double dx, double dy);
    void scroll(double amount);
    void apply(Camera&, Terrain, double dt);
    void rebase(const Camera&, Geo anchor);
    void applyMap(Camera&, Terrain, MapAnchor&, double dt);
};

// Vertical map interaction. The selected surface point remains under the cursor.
struct Globe : MapAnchor {
    static constexpr double wheelGain = .21;
    double altitude{}, goal{};
    explicit Globe(const Camera&);
    void zoom(const Camera&, Terrain, double x, double y, double aspect, double amount);
    void apply(Camera&, Terrain, double dt);
};
Camera tour(int preset, double seconds);
struct SolarTrack;
Vec3 sunlight(double hour);

struct alignas(16) Float4 {
    float x, y, z, w;
};
struct Frame {
    std::array<float, 16> viewProj;
    Float4 eye, rightTan, upTan, forwardTime, sun;
    Float4 viewport; // pixel width, height, minimum metres per pixel, near plane
    Float4 world;
    Float4 globe;         // cos and sin latitude, longitude and latitude texture coordinates
    Float4 grid;          // phase of local mesh, metres per longitude radian on chart, chart available
    Float4 mercator;      // z13 integer tile at camera, fractional offsets
    Float4 stream;        // cosine of longitude, page count, sine of longitude, clouds
    Float4 surfaceOrigin; // camera's sea-level ECEF point modulo 8192 m
    Float4 bay;           // east and south in the bay chart, metres per radian, available
    Float4 site;          // active object chart, as above, plus its numeric ID
    Float4 shadow;        // light-space origin, inverse coverage, enabled
    Float4 sampleInfo{}, lastX{}, lastY{}, lastZ{}; // jitter and previous eye projection
    Float4 weather{}, wind{}; // cloud coverage/base/depth, fog density, wind east/south, rain, seconds
    Float4 advection{};       // east/south drift offset in metres, snow intensity, electrical activity
    Float4 lightning{};       // storm cell X/Z in metres relative to eye, altitude, light pulse
    Float4 ocean{};           // wave weight, mesh LOD floor, innermost pitch and periodic wave clock
    Float4 metering{};        // lock, elapsed seconds, frozen sample count, orbital cloud mask bias
    Float4 cloudHistory{};    // local parcel displacement to the previous eye, history confidence
    Float4 scud{};            // low fragments: cover, base MSL, depth (m), relative optical thickness
    std::array<Float4,4> flashCenters{}; // sample positions along the return stroke, in metres
    Float4 survey{}; // Bay east/south of the northwest corner, inverse span and height scale
    Float4 celestial{1.f,1.f,0.f,1.f}; // inverse AU, solar flux, lunar illumination, solar visibility
    Float4 moon{}; // topocentric direction and apparent radius
    Float4 mirrorView{1.f,1.f,0.f,0.f}; // NDC scale, vertical offset, and upper crop limit
    Float4 season{172.5f,0.f,23.44f,0.f}; // day of year, explicit calendar, solar declination in degrees, terrain shadow weight
    Float4 catalogEast{}, catalogUp{}, catalogSouth{}; // eye basis in equatorial J2000 axes
    Float4 moonPrime{}, moonPole{}; // lunar axes, phase fraction and irradiance
    Vec3 camera{};            // CPU only, at full precision for inter-frame translation

    // Mirrors beamDirection() in frame.glsl. Shadow bounds and shading
    // must follow the same source through sunset and moonrise.
    Float4 beamDirection() const { return celestial.z > 0.f ? moon : sun; }

    bool hasCloudDeck() const {
        // Only skip the deck at full saturation of clearAboveFog() in
        // cloud_field.glsl. A partial inversion can still have a ceiling.
        bool fogOnly = weather.w >= 1.2f && weather.y <= 1200.f && weather.z <= 900.f && weather.x <= .73f;
        return stream.w > 0.f && eye.y < skyCeilingMetres && weather.x > 0.f && !fogOnly;
    }
};
static_assert(offsetof(Frame, camera) == 720);
void surfaceResolution(Frame&, bool waves, double seconds, double ground = 0.);
void reproject(Frame& current, const Frame& previous, uint32_t number);
Frame frameOf(const Camera&, uint32_t width, uint32_t height, double time, double hour, float exposure,
              int debug, const SolarTrack* track = nullptr);
struct Patch {
    float x, z, step, level;
};
std::vector<Patch> visiblePatches(const Frame&, bool cull = true);
std::vector<uint16_t> patchIndices();
} // namespace frog
