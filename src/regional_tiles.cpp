#include "regional_tiles.hpp"
#include "tiles.hpp"
#include <algorithm>
#include <cmath>

namespace frog {
namespace {
struct Vertex {
    int x, y;
};
#include "regional_bounds.inc"

bool inside(std::span<const Vertex> ring, double lat, double lon) {
    double x = lon * 1000., y = lat * 1000.;
    bool odd = false;
    Vertex a = ring.back();
    for (auto b : ring) {
        if ((a.y > y) != (b.y > y) && x < a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y))
            odd = !odd;
        a = b;
    }
    return odd;
}

SurveySource region(double lat, double lon) {
    if (lat >= 45.8 && lat < 47.82 && lon >= 5.94 && lon < 10.48 && inside(switzerland, lat, lon))
        return SurveySource::Swiss;
    auto covered = [&](auto& rings) {
        return std::any_of(std::begin(rings), std::end(rings),
                           [&](auto ring) { return inside(ring, lat, lon); });
    };
    // NAIP only covers the lower 48. Retain the local NOAA cliff survey on Kauai.
    if ((lat > 50 && lat < 73 && ((lon < -129 && covered(alaska)) || (lon > 170 && covered(aleutians)))) ||
        (lat > 18 && lat < 23 && lon > -161 && lon < -154 && !(lat > 22.07 && lon < -159.5 && lon > -159.8) &&
         covered(hawaii)))
        return SurveySource::US;
    if (lat < 24 || lat > 50 || lon < -126 || lon > -66 || !covered(lower48))
        return SurveySource::None;
    // Keep the finest city pages away from the blank margins of the flight.
    if (lat > 40.55 && lat < 40.90 && lon > -74.04 && lon < -73.75 &&
        lon > -74.025 + std::max(0., lat - 40.71) * .45)
        return SurveySource::NewYork;
    return SurveySource::Naip;
}
} // namespace

SurveySource surveySource(TileKey key) {
    if (key.layer == TileLayer::Base || key.z < reliefMin || key.z > aerialMax)
        return SurveySource::None;
    double n = 1 << key.z;
    double lon = (key.x + .5) * 360. / n - 180.;
    double lat = std::atan(std::sinh((.5 - (key.y + .5) / n) * 360. * rad)) / rad;
    auto source = region(lat, lon);
    if (source == SurveySource::None)
        return source;
    if (key.layer == TileLayer::Elevation) {
        if (source == SurveySource::Swiss)
            return key.z <= reliefMax ? source : SurveySource::None;
        // The Mapterhorn z6 archives over Alaska and northern Kauai are
        // mostly capped at z13. Avoid walking an absent pyramid on every move.
        int last = 16;
        if (lat > 50) {
            int x = key.x >> (key.z - 6), y = key.y >> (key.z - 6);
            last = 13;
            if (y >= 14 && y <= 20 && x >= 6 && x <= 9) {
                constexpr int limits[][4] = {{13, 13, 14, 13}, {14, 14, 14, 14}, {13, 14, 14, 14},
                                             {14, 14, 15, 14}, {13, 15, 15, 14}, {13, 13, 14, 14},
                                             {13, 13, 15, 15}};
                last = limits[y - 14][x - 6];
            }
        } else if (lon < -154 && lat > 21.943)
            last = 13;
        return key.z <= last ? SurveySource::US : SurveySource::None;
    }
    if (key.z < aerialMin || source == SurveySource::US)
        return SurveySource::None;
    if (source == SurveySource::NewYork && key.z >= 17)
        return source;
    if (source == SurveySource::Swiss)
        return source;
    return key.z <= 19 ? SurveySource::Naip : SurveySource::None;
}

std::string aerialPath(TileKey k, SurveySource source) {
    auto z = std::to_string(k.z), x = std::to_string(k.x), y = std::to_string(k.y);
    if (source == SurveySource::Swiss)
        return "/1.0.0/ch.swisstopo.swissimage/default/current/3857/" + z + "/" + x + "/" + y + ".jpeg";
    if (source == SurveySource::NewYork)
        return "/tiles/yG5s3afENB5iO9fj/arcgis/rest/services/NYC_Orthos_2024/MapServer/tile/" + z + "/" + y +
               "/" + x;
    // EPSG:3857 uses the WGS84 semi-major axis, not the engine's spherical radius.
    constexpr double half = 6378137. * 180. * rad;
    double span = 2. * half / (1 << k.z);
    auto edge = [span](int v) { return std::to_string(v * span - half); };
    int north = (1 << k.z) - k.y;
    return "/arcgis/rest/services/USGSNAIPImagery/ImageServer/exportImage?bbox=" + edge(k.x) + "," +
           edge(north - 1) + "," + edge(k.x + 1) + "," + edge(north) +
           "&bboxSR=3857&imageSR=3857&size=256,256&f=image&format=jpg&bandIds=0,1,2&compressionQuality=92";
}

int regionalIndex(TileKey k) {
    int level = k.layer == TileLayer::Aerial ? k.z - aerialMin : aerialLevels + k.z - reliefMin;
    return level * 64 + (k.y & 7) * 8 + (k.x & 7);
}

std::vector<TileKey> selectRegional(const Camera& cam, int width, int height, double ground, bool hasBay) {
    auto g = geographic(cam.eye);
    double clearance = std::max(1., g.alt - ground);
    if (!width || !height || clearance > 15000. || cam.pitch > cam.fov * .6)
        return {};
    auto source = region(g.lat, g.lon);
    if (source == SurveySource::None)
        return {};
    double scale = radius * 360. * rad * std::cos(g.lat * rad);
    double vfov = std::tan(cam.fov * .5), hfov = vfov * width / height;
    double dx = std::sin(cam.yaw), dy = -std::cos(cam.yaw);
    double tilt = std::cos(cam.pitch), down = -std::sin(cam.pitch);
    double pitch = std::max(.07, clearance * 2. * vfov / height);
    double target = std::log2(scale / (tileWidth * pitch));
    double aim = clearance * tilt / std::max(.18, down);
    auto bay = bayChart(g);
    bool localBay = hasBay && std::max(std::abs(bay.x), std::abs(bay.z)) < 9000.;
    struct Candidate {
        TileKey key;
        double score;
    };
    std::vector<Candidate> list;
    list.reserve(196);
    // Keep the eye column for collision queries. Project the view frustum
    // onto each level so that wide views spend more pages on the visible
    // ground and oblique views reach across a valley.
    for (auto layer : {TileLayer::Aerial, TileLayer::Elevation}) {
        bool dem = layer == TileLayer::Elevation;
        int first = dem ? reliefMin : aerialMin;
        if (localBay)
            first += 2;
        else if (dem && source != SurveySource::US)
            first = 14; // z13 would be coarser than the baked Swiss inset.
        if (dem && source == SurveySource::NewYork)
            first = 15; // Retain the Central Park survey as the parent.
        int last = std::min(dem ? reliefMax : aerialMax, int(std::ceil(target + .32)) - int(dem));
        // The centre ray travels farther than the vertical clearance on
        // oblique approaches. Match its footprint before filling the edges.
        double centreZoom = target + std::log2(std::max(.18, down)) - int(dem);
        int preferred = std::min(last, int(std::ceil(centreZoom)));
        for (int z = first; z <= last; ++z) {
            double span = scale / (1 << z);
            auto [x, y] = mercator(g, z);
            double altitude = clearance / span;
            double focus = std::min(aim / span, 6.);
            double lead = std::min(focus, 3.);
            int cx = int(x + lead * dx), cy = int(y + lead * dy);
            // 7x7 remains collision-free in the 8x8 page table.
            for (int j = cy - 3; j <= cy + 3; ++j)
                for (int i = cx - 3; i <= cx + 3; ++i) {
                    bool eye = int(x) == i && int(y) == j;
                    double u = i + .5 - x, v = j + .5 - y;
                    double forward = u * dx + v * dy, side = std::abs(u * dy - v * dx);
                    double depth = forward * tilt + altitude * down;
                    double vertical = std::abs(forward * down - altitude * tilt);
                    bool near = std::hypot(u, v) < 1.25;
                    if (!near && (depth < -.7 || side > std::max(0., depth) * hfov + .78 ||
                                  vertical > std::max(0., depth) * vfov + .78))
                        continue;
                    // Give the footprint and its covering parent first
                    // priority. Keep the eye column for collision queries.
                    bool centre = int(x + focus * dx) == i && int(y + focus * dy) == j;
                    double distance = std::hypot(side, forward - focus);
                    double score = near ? std::min(distance, 1.) : distance;
                    if (centre || (eye && dem))
                        score = -3. + .35 * std::abs(z - preferred) + (centre ? 0. : .16);
                    else if (eye)
                        score = -.4;
                    else
                        score += .09 * std::abs(z - preferred);
                    list.push_back({{z, i, j, layer}, score + (dem ? .04 : 0.)});
                }
        }
    }
    std::stable_sort(list.begin(), list.end(), [](auto a, auto b) { return a.score < b.score; });
    std::vector<TileKey> result;
    // Leave room for the old edge while its replacements are fading in.
    int photos = aerialSlots - 4, heights = reliefSlots - 4;
    for (auto item : list) {
        int& free = item.key.layer == TileLayer::Aerial ? photos : heights;
        if (free && surveySource(item.key) != SurveySource::None) {
            --free;
            result.push_back(item.key);
        }
    }
    return result;
}
} // namespace frog
