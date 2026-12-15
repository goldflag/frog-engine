#include "tiles.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace frog {
namespace {
constexpr double tau = 360 * rad;
constexpr double limit = 85.05112878;
struct Scored {
    TileKey key;
    double score;
};
int wrap(int col, int z) {
    return col & ((1 << z) - 1);
}
// Project each regional chart just once. Only tiles wholly inside its
// full-strength area may be dropped, including at the transition corners.
struct ChartBounds {
    TileCoord nw, se;
    ChartBounds(double lat, double lon, double edge) {
        double dy = edge / (radius * rad), dx = dy / std::cos(lat * rad);
        nw = mercator({lat + dy, lon - dx, 0.}, 0);
        se = mercator({lat - dy, lon + dx, 0.}, 0);
    }
    bool covers(TileKey k) const {
        double n = 1 << k.z;
        return k.x >= n * nw.x && k.y >= n * nw.y && k.x + 1 <= n * se.x && k.y + 1 <= n * se.y;
    }
};
std::pair<int, int> slots(TileLayer layer) {
    if (layer == TileLayer::Aerial)
        return {capacity, reliefStart};
    if (layer == TileLayer::Elevation)
        return {reliefStart, totalSlots};
    return {0, capacity};
}
bool contains(const Page& page, TileKey k) {
    return page.layer && page.x == uint32_t(k.x) && page.y == uint32_t(k.y);
}
} // namespace
TileCoord mercator(Geo at, int z) {
    double side = 1 << z;
    double x = .5 + at.lon / 360.;
    return {(x - std::floor(x)) * side,
            std::clamp((.5 - std::asinh(std::tan(std::clamp(at.lat, -limit, limit) * rad)) / tau) * side, 0.,
                       std::nextafter(side, 0.))};
}
int pageIndex(TileKey k) {
    return (k.z - minZoom) * 64 + (k.y & 7) * 8 + (k.x & 7);
}
std::vector<TileKey> selectTiles(const Camera& cam, int width, int height, bool hasAlps, bool hasBay) {
    auto g = geographic(cam.eye);
    Vec3 c = chart(g);
    if (g.alt >= 4500000. || std::abs(g.lat) > limit || cam.pitch > cam.fov * .6 || !width || !height)
        return {};
    if (hasAlps && std::max(std::abs(c.x), std::abs(c.z)) < 16000. && g.alt < 9000.)
        return {};
    const double scale = radius * tau * std::cos(g.lat * rad);
    const double vfov = std::tan(cam.fov * .5);
    const double hfov = vfov * width / height;
    // Target approximately one source pixel per screen pixel at nadir. Tilted
    // views span several zoom levels, prioritised around the view direction.
    const double mpp = std::max(1., (g.alt - 1600.) * 2. * vfov / height);
    const double screenZoom = std::log2(scale / (tileWidth * mpp));
    if (g.alt >= 420000. && screenZoom < 4.65)
        return {};
    int zmax = std::clamp(int(std::ceil(screenZoom + .32)), minZoom, maxZoom);
    double fwdX = std::sin(cam.yaw), fwdY = -std::cos(cam.yaw);
    double tilt = std::cos(cam.pitch), down = -std::sin(cam.pitch);
    double aim = std::clamp((g.alt - 800.) * tilt / std::max(.14, down), 0., 130000.);
    std::vector<Scored> list;
    list.reserve(320);
    static const ChartBounds alps{centerLat, centerLon, 49000.}, bay{bayLat, bayLon, 10800.};
    for (int z = minZoom; z <= zmax; ++z) {
        double span = scale / (1 << z);
        auto [px, py] = mercator(g, z);
        double target = std::min(aim / span, 2.5);
        int cx = int(std::floor(px + fwdX * target)), cy = int(std::floor(py + fwdY * target));
        for (int y = cy - 3; y <= cy + 3; ++y)
            for (int x = cx - 3; x <= cx + 3; ++x) {
                if (y < 0 || y >= (1 << z))
                    continue;
                TileKey key{z, wrap(x, z), y};
                if ((hasAlps && alps.covers(key)) || (hasBay && bay.covers(key)))
                    continue;
                double dx = x + .5 - px, dy = y + .5 - py;
                double forward = fwdX * dx + fwdY * dy, side = std::abs(fwdX * dy - fwdY * dx);
                double altitude = std::max(0., g.alt) / span;
                double depth = forward * tilt + altitude * down;
                double vertical = forward * down - altitude * tilt;
                // Always retain the tile under the camera for collision and picking.
                bool near = std::hypot(dx, dy) < 1.35;
                if (!near && (depth < -1. || side > std::max(0., depth) * hfov + 1.15 ||
                              std::abs(vertical) > std::max(0., depth) * vfov + 1.15))
                    continue;
                double d = std::hypot(side * .88, forward - target);
                if (d > 3.65 && !near)
                    continue;
                // Keep the complete ancestor chain under the aircraft even in
                // grazing views, where the screen centre may be kilometres away.
                // Resolve that column coarse to fine, then fill the view cone.
                double priority = d + .085 * (z - minZoom) - (near ? .32 : 0.);
                if (x == int(px) && y == int(py))
                    priority = -2. + .08 * (z - minZoom);
                else if (near)
                    priority = std::min(priority, std::hypot(dx, dy) + .2);
                list.push_back({key, priority});
            }
    }
    std::stable_sort(list.begin(), list.end(), [](auto a, auto b) { return a.score < b.score; });
    std::vector<TileKey> keys;
    for (auto s : list) {
        if (keys.size() == requestLimit)
            break;
        keys.push_back(s.key);
    }
    return keys;
}

TileSet::TileSet(std::filesystem::path cache, bool online, std::filesystem::path seed, uint64_t diskBudget)
    : io(std::make_unique<TileIO>(std::move(cache), online, diskBudget, std::move(seed))) {
    status.online = online;
}
int TileSet::find(TileKey key) const {
    auto [first, last] = slots(key.layer);
    for (int i = first; i < last; ++i)
        if (entries[i].data && entries[i].data->key == key)
            return i;
    return -1;
}
void TileSet::request() {
    missing.clear();
    status.zoom = status.photoZoom = status.elevationZoom = 0;
    status.surveysWanted = false;
    for (auto key : wanted) {
        status.surveysWanted |= key.layer != TileLayer::Base;
        int i = find(key);
        if (i < 0) {
            missing.push_back(key);
            continue;
        }
        entries[i].touched = frame;
        if (key.layer == TileLayer::Aerial)
            status.photoZoom = std::max(status.photoZoom, key.z);
        if (key.layer == TileLayer::Elevation)
            status.elevationZoom = std::max(status.elevationZoom, key.z);
        status.zoom = std::max(status.zoom, key.z);
    }
    status.wanted = int(wanted.size());
    status.matched = status.wanted - int(missing.size());
    io->request(missing);
}
void TileSet::tick(const Camera& cam, int width, int height, bool hasAlps, double dt, bool immediate,
                   bool hasBay, double ground) {
    ++frame;
    rescan -= dt;
    if (rescan <= 0 || immediate) {
        auto next = selectTiles(cam, width, height, hasAlps, hasBay);
        auto high = selectRegional(cam, width, height, ground, hasBay);
        if (!high.empty()) {
            // Start the centre surveys immediately. Each global page needs
            // two network transfers, so keep those interleaved from the start.
            auto base = std::move(next);
            next.clear();
            size_t i = 0;
            for (size_t j = 0; j < high.size(); ++j) {
                next.push_back(high[j]);
                if (j % 2 && i < base.size())
                    next.push_back(base[i++]);
            }
            next.insert(next.end(), base.begin() + i, base.end());
        }
        if (next != wanted)
            dirty = true;
        wanted = std::move(next);
        request();
        rescan = .10;
    }
    const int before = pending;
    while (pending < uploadLimit) {
        auto result = io->pop();
        if (!result)
            break;
        auto layer = result->key.layer;
        if (result->rgba.size() != (layer == TileLayer::Elevation ? 0 : tilePixels * 4) ||
            result->heights.size() != (layer == TileLayer::Elevation ? reliefPixels
                                       : layer == TileLayer::Aerial  ? 0
                                                                     : tilePixels))
            throw std::runtime_error("Invalid decoded tile");
        if (std::find(missing.begin(), missing.end(), result->key) == missing.end() || find(result->key) >= 0)
            continue;
        auto [first, last] = slots(layer);
        auto it = std::min_element(entries.begin() + first, entries.begin() + last,
                                   [](const Entry& a, const Entry& b) { return a.touched < b.touched; });
        if (it->data)
            ++status.evictions;
        else
            ++status.resident;
        auto source = surveySource(result->key);
        *it = {std::move(result), frame, 0., source};
        copies[pending++] = {int(it - entries.begin()), &*it->data};
        ++status.loaded;
        dirty = true;
    }
    if (pending != before)
        request();
    for (auto& e : entries)
        if (e.data && e.alpha < 1.) {
            e.alpha = immediate ? 1. : std::min(1., e.alpha + dt * 2.5);
            dirty = true;
        }
    if (dirty) {
        rebuild();
        dirty = false;
    }
    status.io = io->stats();
    status.uploads = pending;
}
void TileSet::rebuild() {
    ++generation;
    table.fill({});
    regional = {};
    status.swiss = status.us = status.nyc = false;
    status.coastalSurvey = status.opticalDepth = false;
    // Modulo indexing is collision free in a seven-by-seven window. Retain
    // previously seen outer pages until their slot is needed by a closer one.
    for (int i = 0; i < totalSlots; ++i) {
        auto& e = entries[i];
        if (!e.data)
            continue;
        TileKey k = e.data->key;
        if ((e.data->coastalSurvey || e.data->opticalDepth) &&
            std::find(wanted.begin(), wanted.end(), k) != wanted.end()) {
            status.coastalSurvey |= e.data->coastalSurvey;
            status.opticalDepth |= e.data->opticalDepth;
        }
        bool extra = k.layer != TileLayer::Base;
        int offset = k.layer == TileLayer::Elevation ? reliefStart : 0;
        auto& page = extra ? regional.pages[regionalIndex(k)] : table[pageIndex(k)];
        if (page.layer && entries[offset + (page.layer & 255) - 1].touched > e.touched)
            continue;
        if (extra) {
            auto& limit = regional.limits[k.layer == TileLayer::Elevation];
            limit = std::max(limit, uint32_t(k.z));
            if (std::find(wanted.begin(), wanted.end(), k) != wanted.end()) {
                auto provider = e.source;
                status.swiss |= provider == SurveySource::Swiss;
                status.nyc |= provider == SurveySource::NewYork;
                status.us |= provider == SurveySource::US || provider == SurveySource::Naip;
            }
        }
        uint32_t alpha = uint32_t(std::round(255 * smooth(0., 1., e.alpha)));
        auto mask=e.data->masked ? Page::maskFlag : e.data->bathymetry ? Page::depthFlag : 0u;
        if (e.data->bathymetry && e.data->opticalDepth)
            mask |= Page::opticalFlag;
        page = {uint32_t(k.x), uint32_t(k.y), uint32_t(i + 1 - offset) | (alpha << 8) | mask, 0};
    }
    for (int level = 0; level < aerialLevels + reliefLevels; ++level) {
        int zoom = level < aerialLevels ? aerialMin + level : reliefMin + level - aerialLevels;
        updatePageEdges(std::span<Page, 64>(regional.pages.data() + level * 64, 64), zoom);
    }
    for (int z = minZoom; z <= maxZoom; ++z)
        updatePageEdges(std::span<Page,64>(table.data() + (z - minZoom) * 64, 64), z);
}
void updatePageEdges(std::span<Page,64> table, int z) {
    for (Page& p : table) {
        if (!p.layer)
            continue;
        auto weight = [&](int dx, int dy) -> uint32_t {
            TileKey n{z, wrap(int(p.x) + dx, z), int(p.y) + dy};
            const auto& other = table[(n.y & 7)*8 + (n.x & 7)];
            return contains(other, n) ? ((other.layer >> 8)&255u) : 0u;
        };
        p.edges = weight(-1, 0) | (weight(1, 0) << 8) | (weight(0, -1) << 16) | (weight(0, 1) << 24);
    }
}

int TileSet::zoomAt(Geo at) const {
    if (std::abs(at.lat) >= limit)
        return 0;
    int surveyZoom = 0;
    for (int z = int(regional.limits[1]); z >= reliefMin; --z) {
        auto p = mercator(at, z);
        TileKey k{z, int(p.x), int(p.y), TileLayer::Elevation};
        if (contains(regional.pages[regionalIndex(k)], k)) {
            // A 512-sample tile has twice the linear density of a global tile.
            surveyZoom = z + 1;
            break;
        }
    }
    auto [x, y] = mercator(at, maxZoom);
    for (int z = maxZoom; z > surveyZoom && z >= minZoom; --z) {
        TileKey key{z, int(x) >> (maxZoom - z), int(y) >> (maxZoom - z)};
        const auto& page=table[pageIndex(key)];
        if (!contains(page, key))continue;
        if (page.layer & Page::maskFlag){
            double step=1<<(maxZoom-z);
            if(entries[(page.layer&255u)-1].data->confidence(x/step-key.x,y/step-key.y)<.5)continue;
        }
        return z;
    }
    return surveyZoom;
}

std::optional<HeightLayer::Pixel> TileSet::waterSample(Geo at) const {
    if (std::abs(at.lat) >= limit || !status.resident)
        return std::nullopt;
    auto p = mercator(at, aerialMax);
    // Below z13 a pond may be smaller than a pixel. Sample the finest
    // valid image and fall through coverage holes as the renderer does.
    for (int z = std::max(maxZoom, int(regional.limits[0])); z >= 13; --z) {
        double x = p.x / (1 << (aerialMax - z)), y = p.y / (1 << (aerialMax - z));
        for (auto layer : {TileLayer::Aerial, TileLayer::Base}) {
            bool aerial = layer == TileLayer::Aerial;
            if (aerial ? z < aerialMin : z > maxZoom)
                continue;
            TileKey key{z, int(x), int(y), layer};
            const auto& page = aerial ? regional.pages[regionalIndex(key)] : table[pageIndex(key)];
            if (!contains(page, key))
                continue;
            const auto& tile = *entries[(page.layer & 255) - 1].data;
            if (!aerial && tile.confidence(x - key.x, y - key.y) < .5)
                continue;
            const auto& photo = tile.rgba;
            int u = std::clamp(int((x - key.x) * tileWidth), 0, tileWidth - 1);
            int v = std::clamp(int((y - key.y) * tileWidth), 0, tileWidth - 1);
            auto pos = (v * tileWidth + u) * 4;
            if (aerial && !photo[pos + 3])
                continue;
            return Pixel{photo[pos], photo[pos + 1], photo[pos + 2]};
        }
    }
    return std::nullopt;
}

double overviewAltitude(Geo at, bool hasAlps, const TileSet* tiles) {
    Vec3 p = chart(at);
    if (hasAlps && std::max(std::abs(p.x), std::abs(p.z)) < 54000.)
        return at.alt;
    int zoom = tiles ? tiles->zoomAt(at) : 0;
    // Aim for at least ~300 source pixels across the vertical field of view.
    // An uncached place gets a regional overview with the city at its centre.
    double metres =
        zoom ? radius * tau * std::cos(at.lat * rad) / (tileWidth * (1 << zoom)) : radius * tau / planetWidth;
    return std::max(at.alt, metres * 320.);
}

double TileSet::sample(Geo at, double distance, double base) const {
    if (std::abs(at.lat) >= limit || !status.resident)
        return base;
    return interpolate(at, distance, base, TileLayer::Base);
}
double TileSet::refine(Geo at, double distance, double base) const {
    if (!regional.limits[1] || distance > 18000. || std::abs(at.lat) >= limit)
        return base;
    return interpolate(at, distance, base, TileLayer::Elevation);
}

double TileSet::interpolate(Geo at, double distance, double base, TileLayer layer) const {
    bool high = layer == TileLayer::Elevation;
    int width = high ? reliefWidth : tileWidth;
    int first = high ? reliefMin : minZoom, last = high ? int(regional.limits[1]) : maxZoom;
    auto p = mercator(at, last);
    double parent = 1;
    double result = 0.;
    double maxZ = std::log2(radius * tau * std::cos(at.lat * rad) / width /
                            std::max(high ? .25 : 1., distance / 1152.));
    for (int z = last; z >= first && parent > 1e-4; --z) {
        double x = p.x / (1 << (last - z)), y = p.y / (1 << (last - z));
        TileKey key{z, int(x), int(y), layer};
        const auto& page = high ? regional.pages[regionalIndex(key)] : table[pageIndex(key)];
        if (!contains(page, key))
            continue;
        double u = x - key.x, v = y - key.y;
        auto blend = [&](int shift, double d) {
            return std::lerp(((page.edges >> shift) & 255) / 255., 1., smooth(0., .12, d));
        };
        double alpha = std::min(
            {((page.layer >> 8)&255) / 255., blend(0, u), blend(8, 1. - u), blend(16, v), blend(24, 1. - v)});
        alpha *= smooth(z - 1., z, maxZ) * (1. - smooth(84.7, limit, std::abs(at.lat)));
        const auto& tile = *entries[(high ? reliefStart : 0) + (page.layer & 255) - 1].data;
        if (tile.masked) alpha*=tile.confidence(u,v);
        const auto& h = tile.heights;
        double tx = std::clamp(u * width - .5, 0., width - 1.),
               ty = std::clamp(v * width - .5, 0., width - 1.);
        int i = std::min(int(tx), width - 2), j = std::min(int(ty), width - 2);
        auto row = [&](int r) {
            return std::lerp(double(h[r * width + i]), double(h[r * width + i + 1]), tx - i);
        };
        double value = std::lerp(row(j), row(j + 1), ty - j);
        result += parent * alpha * tile.surfaceMetres(value);
        parent *= 1. - alpha;
    }
    return result + parent * base;
}
} // namespace frog
