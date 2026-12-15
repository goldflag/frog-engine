#include "tiles.hpp"
#include "tile_fixture.hpp"
#include <set>

using namespace test_tiles;
namespace {
TileKey keyAt(Geo p, int z, TileLayer layer) {
    auto [x, y] = mercator(p, z);
    return {z, int(x), int(y), layer};
}

Camera camera(Geo p) {
    Camera cam;
    cam.eye = position(p.lat, p.lon, p.alt);
    cam.pitch = -85 * rad;
    return cam;
}

void coverage() {
    auto photo = [](Geo p, int z = 18) { return surveySource(keyAt(p, z, TileLayer::Aerial)); };
    auto height = [](Geo p, int z = 16) { return surveySource(keyAt(p, z, TileLayer::Elevation)); };
    constexpr Geo swiss{46.5851, 7.9614, 3550}, sf{37.78, -122.43, 200}, nyc{40.7738, -73.971, 180};
    require(photo(swiss, 20) == SurveySource::Swiss && height(swiss, 17) == SurveySource::Swiss,
            "Swiss imagery and terrain over the baked inset");
    require(photo({47.37, 8.54}) == SurveySource::Swiss, "Zurich");
    require(photo(nyc, 20) == SurveySource::NewYork && photo(nyc, 16) == SurveySource::Naip,
            "NYC with NAIP parent");
    for (auto place : {sf, Geo{39.74, -104.99}, Geo{40.86, -72.9}, Geo{24.556, -81.78}})
        require(photo(place) == SurveySource::Naip && height(place) == SurveySource::US, "lower 48");
    for (auto place : {Geo{21.31, -157.85}, Geo{61.21, -149.9}})
        require(photo(place) == SurveySource::None && height(place, 13) == SurveySource::US,
                "no NAIP outside CONUS");
    for (auto place :
         {Geo{51.5, -.12}, Geo{45.46, 9.19}, Geo{43.65, -79.38}, Geo{49.28, -123.12}, Geo{60.72, -135.05}})
        require(selectRegional(camera(place), 1600, 900, 0., false).empty(), "no unrelated survey requests");

    auto cam = camera(swiss);
    auto keys = selectRegional(cam, 1600, 900, 3500., false);
    auto high = selectRegional(cam, 1600, 900, 0., false);
    require(std::find(keys.begin(), keys.end(), keyAt(swiss, 20, TileLayer::Aerial)) != keys.end() &&
                std::find(keys.begin(), keys.end(), keyAt(swiss, 17, TileLayer::Elevation)) != keys.end() &&
                std::none_of(high.begin(), high.end(), [](TileKey key) { return key.z >= 17; }),
            "ground-relative survey selection");
    // The two network workers should start the central photo and DEM on
    // arrival instead of walking the entire coarse pyramid first.
    for (Geo p : {swiss, Geo{34.11806, -118.39760, 715}}) {
        auto overhead = camera(p);
        overhead.pitch = -90 * rad;
        auto first = selectRegional(overhead, 1600, 900, p.alt - 70., false);
        require(first.size() >= 2 && first[0].layer != first[1].layer, "start both surveys");
        for (auto k : {first[0], first[1]})
            require(k == keyAt(p, k.z, k.layer) && k.z >= (k.layer == TileLayer::Aerial ? 19 : 16),
                    "prioritise fine centre tiles");
    }
    cam.pitch = -.07;
    keys = selectRegional(cam, 1600, 900, 3500., false);
    std::set<int> slots;
    int images = 0;
    for (auto k : keys) {
        require(slots.insert(regionalIndex(k)).second, "regional table collision");
        images += k.layer == TileLayer::Aerial;
    }
    require(images <= aerialSlots && keys.size() - images <= reliefSlots, "regional cache bounds");
    Frame frame{};
    frame.eye.y = 3550;
    surfaceResolution(frame, false, 0., 3540.);
    require(frame.ocean.z == finestStep, "high mountains retain the closest mesh ring");
    surfaceResolution(frame, false, 0., 0.);
    require(frame.ocean.z > finestStep, "coarser mesh from altitude");
}

void put(const fs::path& cache, TileKey key, const Bytes& payload) {
    bool aerial = key.layer == TileLayer::Aerial;
    Bytes file{'F', uint8_t(aerial ? 'A' : 'E'), '0', '1'};
    uint32_t hash = 2166136261u;
    for (auto b : payload)
        hash = (hash ^ b) * 16777619u;
    uint32_t length = uint32_t(payload.size());
    for (uint32_t v : {uint32_t(key.z), uint32_t(key.x), uint32_t(key.y), aerial ? length : 0u,
                       aerial ? 0u : length, hash})
        for (int i = 0; i < 4; ++i)
            file.push_back(uint8_t(v >> (8 * i)));
    file.insert(file.end(), payload.begin(), payload.end());
    write(path(cache, key).replace_extension(aerial ? ".aerial" : ".dem"), file);
}

void cacheLayers() {
    Scratch temp;
    auto dem = keyAt({39.74, -104.99}, 16, TileLayer::Elevation);
    TileKey photo{dem.z, dem.x, dem.y, TileLayer::Aerial};
    double n = 1 << dem.z;
    Geo center{std::atan(std::sinh((.5 - (dem.y + .5) / n) * 360. * rad)) / rad,
               (dem.x + .5) / n * 360. - 180., 1650};
    // 512-square lossless WebP, Terrarium RGB (132,210,128) = 1234.5 m.
    Bytes data{0x52, 0x49, 0x46, 0x46, 0x2e, 0,    0,    0,    0x57, 0x45, 0x42, 0x50, 0x56, 0x50,
               0x38, 0x4c, 0x22, 0,    0,    0,    0x2f, 0xff, 0xc1, 0x7f, 0,    7,    0x50, 0xe9,
               0x12, 0x16, 0xb0, 0xff, 1,    0x81, 0x40, 0xb2, 0xbf, 0xf7, 0x0c, 0x45, 0xf4, 0x3f,
               0xe3, 0x3f, 0xff, 0xf9, 0xcf, 0x7f, 0xfe, 0xf3, 0x9f, 0xff, 0xfc, 0x1f};
    put(temp.path, dem, data);
    auto base = fixture(photo);
    uint32_t length = base[16] + 256 * base[17];
    Bytes jpg(base.begin() + 28, base.begin() + 28 + length);
    // ImageServer JPEG trailer. The zlib stream expands to 8192 bytes of set bits.
    jpg.insert(jpg.end(),
               {0x78, 0xda, 0xed, 0xc1, 1, 0x0d, 0, 0, 0,    0xc2, 0xa0, 0xfe, 0xa9, 0x6f, 0x0e, 0x37,
                0xa0, 0,    0,    0,    0, 0,    0, 0, 0x80, 0x77, 3,    0xf4, 0xa3, 0xe1, 0xd2});
    for (int i = 0; i < 4; ++i)
        jpg.push_back(uint8_t(length >> (8 * i)));
    put(temp.path, photo, jpg);
    auto cam = camera(center);
    auto check = [&](bool image, bool elevation) {
        TileSet tiles(temp.path, false, {}, 1024 * 1024);
        waitFor(
            [&] {
                tiles.tick(cam, 1600, 900, false, .02, true, false, 1600.);
                tiles.submitted();
                return tiles.stats().loaded == uint64_t(image + elevation) &&
                       tiles.stats().io.failures == uint64_t(!image) + uint64_t(!elevation);
            },
            "offline regional decode");
        const auto& table = tiles.surveys();
        auto stats = tiles.stats();
        require(stats.surveysWanted && stats.photoZoom == (image ? 16 : 0) &&
                    stats.elevationZoom == (elevation ? 16 : 0),
                "diagnostics report loaded surveys even when a higher zoom is requested");
        require(table.limits[0] == (image ? 16 : 0) && table.limits[1] == (elevation ? 16 : 0),
                "independent layer limits");
        if (image)
            require((table.pages[regionalIndex(photo)].layer & 255) == capacity + 1, "aerial array offset");
        if (elevation)
            require((table.pages[regionalIndex(dem)].layer & 255) == 1, "DEM array offset");
        require(tiles.waterSample(center).has_value() == image, "aerial colour for lake probes");
        require(tiles.zoomAt(center) == (elevation ? 17 : 0), "DEM sample density");
        Terrain t{.pages = &tiles};
        require(std::abs(t.surface(center) - (elevation ? 1234.5 : 0.)) < .001, "camera surface height");
        require(tiles.refine(center, 19000., 74.) == 74., "distance fallback");
        auto edge = center;
        edge.lon = dem.x / n * 360. - 180.;
        require(std::abs(tiles.refine(edge, 0., 74.) - 74.) < .001, "missing neighbour edge fade");
        require(tiles.stats().io.downloads == 0, "offline");
    };
    check(true, true);
    auto broken = jpg;
    broken.back() = 255;
    put(temp.path, photo, broken);
    check(false, true);
    put(temp.path, photo, jpg);
    data[21] = 1; // Invalid DEM width, but a valid file checksum.
    put(temp.path, dem, data);
    check(true, false);
}
} // namespace
int main() {
    try {
        coverage();
        cacheLayers();
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
