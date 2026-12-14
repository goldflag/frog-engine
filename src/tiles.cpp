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
double tileLatitude(double row, int zoom) {
    return std::atan(std::sinh((.5 - row / (1 << zoom)) * tau)) / rad;
}
bool coveredByAlps(TileKey k) {
    // Exclude only tiles entirely inside the full-strength area of the local layer.
    Vec3 nw = chart({tileLatitude(k.y, k.z), 360. * k.x / (1 << k.z) - 180., 0});
    Vec3 se = chart({tileLatitude(k.y + 1, k.z), 360. * (k.x + 1) / (1 << k.z) - 180., 0});
    return nw.x >= -49000. && nw.z >= -49000. && se.x <= 49000. && se.z <= 49000.;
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
std::vector<TileKey> selectTiles(const Camera& cam, int width, int height, bool local) {
    auto g = geographic(cam.eye);
    Vec3 c = chart(g);
    if (g.alt >= 4500000. || std::abs(g.lat) > limit || cam.pitch > cam.fov * .6 || !width || !height)
        return {};
    if (local && std::max(std::abs(c.x), std::abs(c.z)) < 16000. && g.alt < 9000.)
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
                if (local && coveredByAlps(key))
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
                double priority = d + .115 * (z - minZoom) + (near ? -.32 : 0.);
                if (z <= 8)
                    priority -= .24;
                list.push_back({key, priority});
            }
    }
    std::sort(list.begin(), list.end(), [](auto a, auto b) { return a.score < b.score; });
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
    for (int i = 0; i < capacity; ++i)
        if (entries[i].data && entries[i].data->key == key)
            return i;
    return -1;
}
void TileSet::request() {
    missing.clear();
    status.zoom = 0;
    for (auto key : wanted) {
        int i = find(key);
        if (i < 0)
            missing.push_back(key);
        else
            entries[i].touched = frame;
        status.zoom = std::max(status.zoom, key.z);
    }
    status.wanted = int(wanted.size());
    status.matched = status.wanted - int(missing.size());
    io->request(missing);
}
void TileSet::tick(const Camera& cam, int width, int height, bool hasAlps, double dt, bool immediate) {
    ++frame;
    rescan -= dt;
    if (rescan <= 0 || immediate) {
        auto next = selectTiles(cam, width, height, hasAlps);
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
        if (result->rgba.size() != tilePixels * 4 || result->heights.size() != tilePixels)
            throw std::runtime_error("Invalid decoded tile");
        if (std::find(missing.begin(), missing.end(), result->key) == missing.end() || find(result->key) >= 0)
            continue;
        auto it = std::min_element(entries.begin(), entries.end(),
                                   [](const Entry& a, const Entry& b) { return a.touched < b.touched; });
        if (it->data)
            ++status.evictions;
        else
            ++status.resident;
        *it = {std::move(result), frame, 0.};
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
    table.fill({});
    // Modulo indexing is collision free in a seven-by-seven window. Retain
    // previously seen outer pages until their slot is needed by a closer one.
    for (int i = 0; i < capacity; ++i) {
        auto& e = entries[i];
        if (!e.data)
            continue;
        TileKey k = e.data->key;
        auto& page = table[pageIndex(k)];
        if (page.layer && entries[(page.layer & 255) - 1].touched > e.touched)
            continue;
        uint32_t alpha = uint32_t(std::round(255 * smooth(0., 1., e.alpha)));
        page = {uint32_t(k.x), uint32_t(k.y), uint32_t(i + 1) | (alpha << 8), 0};
    }
    for (int j = 0; j < tableSize; ++j) {
        Page& p = table[j];
        if (!p.layer)
            continue;
        auto weight = [&](int dx, int dy) -> uint32_t {
            int z = j / 64 + minZoom;
            TileKey n{z, wrap(int(p.x) + dx, z), int(p.y) + dy};
            const auto& other = table[pageIndex(n)];
            return contains(other, n) ? (other.layer >> 8) : 0u;
        };
        p.edges = weight(-1, 0) | (weight(1, 0) << 8) | (weight(0, -1) << 16) | (weight(0, 1) << 24);
    }
}

int TileSet::zoomAt(Geo at) const {
    if (std::abs(at.lat) >= limit)
        return 0;
    auto [x, y] = mercator(at, maxZoom);
    for (int z = maxZoom; z >= minZoom; --z) {
        TileKey key{z, int(x) >> (maxZoom - z), int(y) >> (maxZoom - z)};
        if (contains(table[pageIndex(key)], key))
            return z;
    }
    return 0;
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
    auto p = mercator(at, maxZoom);
    double parent = 1;
    double result = 0.;
    double maxZ =
        std::log2(radius * tau * std::cos(at.lat * rad) / tileWidth / std::max(1., distance / 1152.));
    for (int z = maxZoom; z >= minZoom && parent > 1e-4; --z) {
        double x = p.x / (1 << (maxZoom - z)), y = p.y / (1 << (maxZoom - z));
        TileKey key{z, int(x), int(y)};
        auto& page = table[pageIndex(key)];
        if (!contains(page, key))
            continue;
        double u = x - key.x, v = y - key.y;
        auto blend = [&](int shift, double d) {
            return std::lerp(((page.edges >> shift) & 255) / 255., 1., smooth(0., .12, d));
        };
        double alpha = std::min(
            {(page.layer >> 8) / 255., blend(0, u), blend(8, 1. - u), blend(16, v), blend(24, 1. - v)});
        alpha *= smooth(z - 1., z, maxZ) * (1. - smooth(84.7, limit, std::abs(at.lat)));
        const auto& h = entries[(page.layer & 255) - 1].data->heights;
        double tx = std::clamp(u * 256. - .5, 0., 255.), ty = std::clamp(v * 256. - .5, 0., 255.);
        int i = std::min(int(tx), 254), j = std::min(int(ty), 254);
        auto row = [&](int r) {
            return std::lerp(double(h[r * 256 + i]), double(h[r * 256 + i + 1]), tx - i);
        };
        result += parent * alpha * std::lerp(row(j), row(j + 1), ty - j);
        parent *= 1. - alpha;
    }
    return result + parent * base;
}
} // namespace frog
