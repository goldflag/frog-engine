#include "park_survey.hpp"
#include "central_park.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>

namespace frog {
namespace {
constexpr double lat = 40.7824521, lon = -73.96553865, angle = 28.892787 * rad;
constexpr double metre = radius * rad;
const double c = std::cos(angle), s = std::sin(angle), east = metre * std::cos(lat * rad);
constexpr int width = 832, lengthM = 4096, pitch = 4;
constexpr int cols = width / pitch, rows = lengthM / pitch;
constexpr int n = vectorGroundSide;

Vec3 chart(double dx, double dz) {
    return {dx * c + dz * s + width * .5, 0, dz * c - dx * s + lengthM * .5};
}
bool inside(Vec3 p) {
    return p.x >= 0 && p.z >= 0 && p.x < width && p.z < lengthM;
}
bool overlaps(TileKey key) {
    if (key.z < 12 || key.z > 15)
        return false;
    // Only six z14 sheets touch the interior. Expand the range one
    // sheet for the perimeter, then compare at the requested zoom.
    int step = 1 << (15 - key.z);
    return key.x * step < 4827 * 2 && (key.x + 1) * step > 4824 * 2 && key.y * step < 6157 * 2 &&
           (key.y + 1) * step > 6154 * 2;
}
} // namespace

bool ParkSurvey::load(const std::filesystem::path& path, bool vectors) {
    terrain.clear();
    crowns.clear();
    std::ifstream in(path, std::ios::binary);
    std::array<uint8_t, 16> header{};
    if (!in.read(reinterpret_cast<char*>(header.data()), header.size()))
        return false;
    std::string_view format(reinterpret_cast<char*>(header.data()), 4);
    if (format != "FCP1" && format != "FCP2")
        return false;
    auto read = [](const uint8_t* a) {
        return a[0] | (uint32_t(a[1]) << 8) | (uint32_t(a[2]) << 16) | (uint32_t(a[3]) << 24);
    };
    auto size = read(header.data() + 4), count = read(header.data() + 8);
    if (size != rows * cols || !count || count > 22000)
        return false;
    std::vector<uint8_t> data(2 * size + 6 * count);
    if (!in.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size())) ||
        in.peek() != std::char_traits<char>::eof())
        return false;
    uint32_t hash = 2166136261u;
    for (auto b : data)
        hash = (hash ^ b) * 16777619u;
    if (hash != read(header.data() + 12))
        return false;
    auto get = [&](size_t i) { return uint16_t(data[2 * i] + 256u * data[2 * i + 1]); };
    if (vectors) {
        crowns.reserve(count);
        for (size_t i = size; i < data.size() / 2; i += 3) {
            auto profile = get(i + 2);
            auto height = profile & 255;
            bool valid = format == "FCP2" ? profile < 2048 && height >= 4 : profile <= 180 && height >= 8;
            if (get(i) >= width || get(i + 1) >= lengthM || !valid || height > 180) {
                crowns.clear();
                return false;
            }
            // Legacy surveys only have trees, with no spread measurement.
            if (format == "FCP1")
                profile = std::max<int>(height, 15) | (3 << 8);
            crowns.push_back({get(i), get(i + 1), profile});
        }
    } else {
        terrain.reserve(size);
        for (size_t i = 0; i < size; i++) {
            auto h = get(i);
            if (h > 100 * 16) {
                terrain.clear();
                return false;
            }
            terrain.push_back(h);
        }
    }
    return true;
}

bool ParkSurvey::contains(Geo at) {
    return inside(chart((at.lon - lon) * east, (lat - at.lat) * metre));
}

void ParkSurvey::apply(TilePixels& tile) const {
    if (terrain.empty() || !overlaps(tile.key) || tile.heights.size() != 256 * 256)
        return;
    auto [zoom, i, j, layer] = tile.key;
    double step = 360. / (256 << zoom);
    double start = (step * (256 * i + .5) - 180. - lon) * east;
    for (int y = 0; y < 256; y++) {
        double a = std::sinh((180. - step * (256 * j + y + .5)) * rad);
        double dz = (lat - std::atan(a) / rad) * metre;
        for (int x = 0; x < 256; x++) {
            auto p = chart(start + step * x * east, dz);
            if (!inside(p))
                continue;
            double u = std::clamp(p.x / pitch - .5, 0., cols - 1.);
            double v = std::clamp(p.z / pitch - .5, 0., rows - 1.);
            int col = std::min(int(u), cols - 2), row = std::min(int(v), rows - 2);
            auto sample = [&](int r) {
                auto* src = terrain.data() + r * cols + col;
                return std::lerp(double(src[0]), double(src[1]), u - col);
            };
            double h = std::lerp(sample(row), sample(row + 1), v - row) * (TilePixels::unitsPerMetre / 16.);
            double edge = std::min({p.x, p.z, width - p.x, lengthM - p.z});
            double blend = smooth(2., 36., edge) * (zoom == 12 ? .66 : 1.);
            auto& value = tile.heights[y * 256 + x];
            value = uint16_t(std::lerp(double(value), h, blend) + .5);
        }
    }
}

void ParkSurvey::apply(VectorTile& tile) const {
    if (crowns.empty() || tile.key.z != 14 || !overlaps(tile.key) || tile.ground.size() != 4 * n * n ||
        (!tile.surface.empty() && tile.surface.size() != n * n) || tile.span <= 0.)
        return;
    double shiftX = (tile.origin.lon - lon) * east, shiftZ = (lat - tile.origin.lat) * metre;
    double scale = std::cos(lat * rad) / std::cos(tile.origin.lat * rad);
    std::erase_if(tile.trees, [&](VectorTree t) {
        return inside(chart(shiftX + t.center.x * scale, shiftZ + t.center.z));
    });
    auto coord = [](double t) { return std::clamp(int(t * n), 0, n - 1); };
    // Reciprocal transform for the detected peaks. Use Mercator rows
    // for ownership, matching the east and south half-open tile bounds.
    double north = (lat - std::atan(std::sinh((1. - tile.key.y / 8192.) * 180. * rad)) / rad) * metre;
    double south = (lat - std::atan(std::sinh((1. - (tile.key.y + 1) / 8192.) * 180. * rad)) / rad) * metre;
    std::vector<bool> bank(n * n);
    for (auto crown : crowns) {
        if (tile.trees.size() >= maxVectorTrees)
            break;
        double a = crown.x + .5 - width * .5, b = crown.z + .5 - lengthM * .5;
        double e = a * c - b * s, z = a * s + b * c;
        double x = (e - shiftX) / scale;
        if (x < -tile.span * .5 || x >= tile.span * .5 || z < north || z >= south)
            continue;
        auto row = coord((z - north) / (south - north)), col = coord(x / tile.span + .5);
        auto idx = row * n + col;
        auto* cover = tile.ground.data() + 4 * idx;
        if (cover[0] > 160 || (!tile.surface.empty() && (tile.surface[idx] >> 16)))
            continue;
        if (centralParkMasonry({lat - z / metre, lon + e / east, 0}))
            continue;
        bool overhang = cover[1] > 45;
        if (overhang) {
            // The laser sees the tips over the lake. Look one ground
            // sample inland for the closest unpaved, vegetated footing.
            // Keep each tree on its own page and out of the open water.
            int target = -1;
            double limit = 4.8;
            for (int r = std::max(0, row - 1); r <= std::min(n - 1, row + 1); r++)
                for (int k = std::max(0, col - 1); k <= std::min(n - 1, col + 1); k++) {
                    int cell = r * n + k;
                    auto* land = tile.ground.data() + 4 * cell;
                    if (bank[cell] || land[0] > 56 || land[1] > 23 || land[2] < 145 || land[3] < 110 ||
                        (!tile.surface.empty() && (tile.surface[cell] >> 16)))
                        continue;
                    double px = ((k + .5) / n - .5) * tile.span;
                    double pz = std::lerp(north, south, (r + .5) / n);
                    double d = std::hypot(px - x, pz - z);
                    double eastM = shiftX + px * scale;
                    if (d >= limit || !inside(chart(eastM, pz)) ||
                        centralParkMasonry({lat - pz / metre, lon + eastM / east, 0}))
                        continue;
                    target = cell;
                    limit = d;
                }
            if (target < 0)
                continue;
            x = ((target % n + .5) / n - .5) * tile.span;
            z = std::lerp(north, south, (target / n + .5) / n);
            idx = target;
        }
        bank[idx] = true;
        uint32_t key = (uint32_t(crown.x) << 16) | crown.z;
        key = (key ^ (key >> 15)) * 0x7feb352du;
        key = (key ^ (key >> 16)) * 0x846ca68bu;
        key ^= key >> 16;
        // FCP2 stores spread in the spare bits of each height word.
        // A quarter-metre height below 15 identifies a shrub patch.
        // Leave the high half intact for streaming and distance thinning.
        uint32_t height = crown.profile & 255u, spread = crown.profile >> 8u;
        bool conifer = !overhang && height >= 15 && (key & 255) < 12;
        uint32_t traits = (key & 0xffff1c00u) | (spread << 13u) | (conifer ? 256u : 0u) | height;
        // Low, spreading profiles for broadleaves arching over the bank.
        if (overhang)
            traits = (traits & ~0x1c00u) | ((key & 1u ? 2u : 6u) << 10u);
        tile.trees.push_back({{float(x), float(z - shiftZ)}, traits});
    }
}
} // namespace frog
