#include "district.hpp"
#include "landmarks.hpp"
#include "alamo.hpp"
#include "bay_houses.hpp"
#include "bay_profiles.hpp"
#include <algorithm>
#include <bit>
#include <fstream>
#include <stdexcept>
#include <string>

namespace frog {
namespace {
namespace fs = std::filesystem;
constexpr uint32_t featureLimit = 1000000;
constexpr uint32_t treeLimit = 5000000;
constexpr float halfWidth = float(bayExtent * .5);

struct Source {
    uint64_t id;
    uint32_t start, n, index, length;
    float height, minimum;
    uint32_t flags, color;
};
static_assert(sizeof(Source) == 40 && std::endian::native == std::endian::little);
template <typename T> void read(std::ifstream& f, std::vector<T>& dst, size_t count) {
    auto start = dst.size();
    dst.resize(start + count);
    if (!f.read(reinterpret_cast<char*>(dst.data() + start), std::streamsize(count * sizeof(T))))
        throw std::runtime_error("Truncated district data");
}

uint32_t facade(uint32_t seed, const Source& feature, float area) {
    // Colour and use follow the source identity even on a district boundary.
    // Muted stucco, painted timber houses, concrete, offices and glazed towers.
    constexpr uint32_t homes[] = {0xcfc2a7, 0xe2d7c0, 0xb0ada6, 0xd0cdc0, 0xceac8c, 0xb6b8aa,
                                  0xdeddd4, 0xd7baaf, 0x9fafa9, 0xd2c7aa, 0xefe2c7, 0x9eaaa9};
    constexpr uint32_t offices[] = {0xb7b1a4, 0xe0d4bf, 0x958375, 0x9fa9a9, 0xddd6c8, 0xc2b9a9,
                                    0x9d8572, 0xa59789, 0xae7d67, 0xdad0ba, 0xc4c1b6, 0xc5bdb2};
    bool house = (feature.flags & 2) || (!(feature.flags & 12) && area < 350 && feature.height < 16);
    bool warehouse = (feature.flags & 8) || (area > 1500 && feature.height < 13);
    bool glass = feature.height > 28 && seed % 100 < (feature.height > 82 ? 55u : 23u);
    bool pitched =
        !(feature.flags & 256) && ((feature.flags & 16) || (house && feature.height < 12 && seed % 5 == 0));
    auto color = (house ? homes : offices)[(seed >> 10) % std::size(homes)];
    if (feature.color)
        color = feature.color & 0xffffff;
    return color | (house ? 1u << 24 : 0) | (warehouse ? 1u << 25 : 0) | (glass ? 1u << 26 : 0) |
           (pitched ? 1u << 27 : 0) | (feature.flags & 4 ? 1u << 31 : 0);
}

} // namespace

// A service core must fit the actual outline. Start at the oriented-box
// centre. On a concave block fall back to the best inscribed ear and shrink
// the square to the distance from the nearest exterior edge.
Float4 equipment(const Point* loop, const uint32_t* indices, uint32_t n, Point p) {
    bool inside = false;
    float r = 100000;
    for (uint32_t i = 0, j = n - 1; i < n; j = i++) {
        auto a = loop[i], b = loop[j];
        auto dx = b.x - a.x, dz = b.z - a.z;
        if ((a.z > p.z) != (b.z > p.z) && p.x < a.x + dx * (p.z - a.z) / dz)
            inside = !inside;
        float u = p.x - a.x, v = p.z - a.z;
        float t = std::clamp((u * dx + v * dz) / std::max(.00001f, dx * dx + dz * dz), 0.f, 1.f);
        u -= t * dx;
        v -= t * dz;
        r = std::min(r, u * u + v * v);
    }
    r = inside ? std::sqrt(r) : 0.f;
    if (r < 2.5f) {
        for (uint32_t i = 0; i < n - 2; i++) {
            Point a = loop[indices[i * 3]], b = loop[indices[i * 3 + 1]], c = loop[indices[i * 3 + 2]];
            float la = std::hypot(b.x - c.x, b.z - c.z), lb = std::hypot(a.x - c.x, a.z - c.z),
                  lc = std::hypot(a.x - b.x, a.z - b.z);
            float sum = la + lb + lc;
            if (sum < .01f)
                continue;
            float score = std::abs((b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x)) / sum;
            if (score > r) {
                r = score;
                p = {(a.x * la + b.x * lb + c.x * lc) / sum, (a.z * la + b.z * lb + c.z * lc) / sum};
            }
        }
    }
    return {p.x, p.z, std::min(18.f, .94f * r), 0.};
}

namespace {
void addBuildings(const fs::path& path, Terrain terrain, District& out) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    auto bytes = file.tellg();
    uint32_t header[4]{};
    if (!file.seekg(0).read(reinterpret_cast<char*>(header), sizeof(header)) || header[0] != 0x33304246u ||
        header[1] > featureLimit || header[2] > 8000000 || header[3] > 24000000 ||
        bytes != std::streamoff(16 + header[1] * sizeof(Source) + header[2] * sizeof(Point) +
                                header[3] * sizeof(uint32_t)))
        throw std::runtime_error("Invalid FB03 building pack in " + path.string());
    std::vector<Source> features;
    read(file, features, header[1]);
    read(file, out.points, header[2]);
    read(file, out.triangles, header[3]);
    for (auto p : out.points)
        if (!(std::abs(p.x) < 16000 && std::abs(p.z) < 16000))
            throw std::runtime_error("Building vertex outside the source region");
    out.buildings.reserve(features.size());
    std::vector<uint64_t> identity(out.points.size());
    auto ground = [grid = terrain.bay](Point p) { return float(elevation(grid, p.x, p.z, bayExtent) * .1); };
    auto profiles = bay::readProfile(path.parent_path() / "bay.houses.bin", 0x31424846u,
                                     std::as_bytes(std::span(features)), features.size(), features.size());
    for (size_t iFeature = 0; iFeature < features.size(); ++iFeature) {
        auto f = features[iFeature];
        bay::Residence home{};
        if (!profiles.empty() && (f.flags & 46u) == 2u && f.minimum == 0)
            home.record = profiles[iFeature];
        if (f.n < 3 || f.n > shapes[std::size(shapes) - 1] || f.n > out.points.size() ||
            f.start > out.points.size() - f.n || f.length % 3 || f.length > 3 * (f.n - 2) ||
            f.length > out.triangles.size() || f.index > out.triangles.size() - f.length ||
            !(f.minimum >= 0 && f.height > f.minimum && f.height < 1200))
            throw std::runtime_error("Invalid footprint record");
        for (uint32_t i = 0; i < f.length; i++)
            if (out.triangles[f.index + i] >= f.n)
                throw std::runtime_error("Roof vertex outside footprint");
        if (f.length != 3 * (f.n - 2))
            throw std::runtime_error("Incomplete roof triangulation");
        auto* loop = out.points.data() + f.start;
        identity[f.start] = f.id;
        float longest = 0;
        Point axis{}, sum{};
        for (uint32_t i = 0; i < f.n; i++) {
            Point a = loop[i], b = loop[(i + 1) % f.n];
            float dx = b.x - a.x, dz = b.z - a.z;
            float d = dx * dx + dz * dz;
            if (d > longest) {
                axis = {dx, dz};
                longest = d;
            }
            sum.x += a.x;
            sum.z += a.z;
        }
        if (longest < .01f)
            continue;
        axis.x /= std::sqrt(longest);
        axis.z /= std::sqrt(longest);
        float low = 9999, high = -9999, x0 = 99999, z0 = 99999, x1 = -99999, z1 = -99999;
        for (uint32_t i = 0; i < f.n; i++) {
            auto p = loop[i];
            float h = ground(p), x = p.x * axis.x + p.z * axis.z, z = p.z * axis.x - p.x * axis.z;
            low = std::min(low, h);
            high = std::max(high, h);
            x0 = std::min(x0, x);
            x1 = std::max(x1, x);
            z0 = std::min(z0, z);
            z1 = std::max(z1, z);
        }
        float u = (x0 + x1) * .5f, v = (z0 + z1) * .5f;
        Point center{u * axis.x - v * axis.z, u * axis.z + v * axis.x};
        if (std::max(std::abs(center.x), std::abs(center.z)) > 10800 ||
            replacesFootprint(sum.x / f.n, sum.z / f.n, f.height))
            continue;
        float w = (x1 - x0) * .5f, d = (z1 - z0) * .5f;
        if (w < .15f || d < .15f)
            continue;
        // Sink foundations through the low side on steep streets, without
        // tilting the window grid. A raised Overture part has a genuine void.
        f.height = home.height(f.height, f.flags);
        float datum = ground(center);
        if (f.minimum == 0)
            datum = std::max(datum, high - std::min(f.height * .45f, 3.f));
        float base = f.minimum > 0 ? datum + f.minimum : low - 2.2f;
        float top = datum + f.height;
        float dy = (top - base) * .5f;
        uint32_t bin = 1;
        while (f.n > shapes[bin])
            ++bin;
        uint32_t seed = recipe(f.id);
        auto paint = facade(seed, f, 4 * w * d);
        auto style = home.describe(seed, f.flags, f.color, f.n, w, d, f.height, paint);
        if (style && (paint & (1u << 27)) && f.n > 4) {
            // An ear crossing the ridge needs up to three triangles. Use
            // the first existing draw with room, retaining the true count.
            auto required = architecture::roofVertices(f.n, {}, true);
            while (shapes[bin] * 9 - 6 < required)
                ++bin;
        }
        Float4 kit{};
        if (!(paint & (1u << 27)) && f.height > 4.f && ((f.height > 13 || seed % 4 != 0) && f.minimum == 0))
            kit = equipment(loop, out.triangles.data() + f.index, f.n, center);
        kit.w = float(style);
        out.buildings.push_back(
            {{center.x, top, center.z, std::sqrt(w * w + d * d + dy * dy) + 1.f + kit.z * .28f},
             {axis.x, axis.z, w, d},
             f.start,
             f.n,
             f.index,
             bin,
             seed,
             paint,
             base,
             datum,
             kit});
    }
    // The world producer usually supplies 256 m groups. Repartition here so
    // that a differently ordered source leads to the same draw set.
    auto key = [](const Building& b) {
        return int((b.center.x + halfWidth) / 256) + 96 * int((b.center.z + halfWidth) / 256);
    };
    std::sort(out.buildings.begin(), out.buildings.end(), [&](const Building& a, const Building& b) {
        return key(a) != key(b) ? key(a) < key(b) : a.seed < b.seed;
    });
    out.identities.reserve(out.buildings.size());
    for (uint32_t i = 0; i < out.buildings.size();) {
        uint32_t start = i;
        Float4 lo{99999, 99999, 99999, 0}, hi{-99999, -99999, -99999, 0};
        while (i < out.buildings.size() && key(out.buildings[start]) == key(out.buildings[i]) &&
               i - start < 256) {
            auto& b = out.buildings[i++];
            out.identities.push_back(identity[b.first]);
            float r = std::hypot(b.axes.z, b.axes.w);
            lo.x = std::min(lo.x, b.center.x - r);
            hi.x = std::max(hi.x, b.center.x + r);
            lo.y = std::min(lo.y, b.base);
            hi.y = std::max(hi.y, b.center.y + b.equipment.z * .28f);
            lo.z = std::min(lo.z, b.center.z - r);
            hi.z = std::max(hi.z, b.center.z + r);
            ++out.table.draws[b.bin].capacity;
        }
        float r = std::hypot(hi.x - lo.x, hi.y - lo.y, hi.z - lo.z) * .5f + 2;
        out.groups.push_back(
            {{(lo.x + hi.x) * .5f, (lo.y + hi.y) * .5f, (lo.z + hi.z) * .5f, r}, start, i - start, 0, 0});
    }
}

void addGarden(District& out) {
    auto plants = rooftopGarden();
    const float h = float(plants.front().center.y);
    auto first = uint32_t(out.trees.size());
    auto pack = [](double coord) { return uint32_t(std::round((coord + halfWidth) / .375)); };
    for (auto& plant : plants) {
        auto p = plant.center;
        out.trees.push_back({pack(p.x) | (pack(p.z) << 16),
                             (plant.seed & 0xfffffe00u) | uint32_t(std::round(plant.height * 4))});
    }
    // A nonzero last word overrides terrain height for a whole planted group.
    auto center = bayChart({37.789101, -122.396888, 0});
    out.groups.push_back({{float(center.x), h, float(center.z), 232.f},
                          first,
                          uint32_t(plants.size()),
                          1,
                          std::bit_cast<uint32_t>(h)});
}
void addTrees(const fs::path& path, District& out, bool street = false) {
    if (!fs::exists(path))
        return;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    auto bytes = file.tellg();
    const uint32_t maxCount = street ? 200000 : treeLimit;
    if (bytes < 0 || bytes % sizeof(Crown) || size_t(bytes) / sizeof(Crown) > maxCount)
        throw std::runtime_error("Invalid canopy data in " + path.string());
    file.seekg(0);
    uint32_t first = uint32_t(out.trees.size());
    read(file, out.trees, size_t(bytes) / sizeof(Crown));
    auto key = [](Crown c) { return (c.position & 0xfe00fe00u); };
    if (street) {
        auto records = std::span(out.trees).subspan(first);
        auto ficus = bay::readProfile(path.parent_path() / "bay.ficus.bin", 0x31464346u,
                                      std::as_bytes(records), records.size(), (records.size() + 7) / 8);
        uint32_t previous = 0;
        for (size_t i = first; i < out.trees.size(); ++i) {
            const auto c = out.trees[i];
            uint32_t size = c.traits & 255u;
            if (size < 12 || size > 119 || (c.traits >> 30u) > 2u || key(c) < previous)
                throw std::runtime_error("Invalid street tree in " + path.string());
            previous = key(c);
            size_t j = i - first;
            uint32_t profile = c.traits;
            if (!ficus.empty() && (ficus[j / 8] & (1u << (j & 7))) && !(profile & 0xc0000100u))
                profile |= 3u << 30;
            out.trees[i].traits = alamo::streetTree(c.position, profile);
        }
        out.table.firstStreetTree = first;
        out.table.streetTreeCount = uint32_t(out.trees.size()) - first;
    }
    for (uint32_t i = first; i < out.trees.size();) {
        auto id = key(out.trees[i]);
        auto start = i;
        while (i < out.trees.size() && key(out.trees[i]) == id)
            ++i;
        float x = (id & 65535) * .375f - halfWidth + 96;
        float z = (id >> 16) * .375f - halfWidth + 96;
        out.groups.push_back({{x, 0, z, 176}, start, i - start, 1, 0});
    }
}

// Bound each indirect forest list by the densest square which can enclose
// its view circle. Use an integral image so a new region or denser survey
// needs neither a hard cap nor storage for every crown at every detail level.
void sizeForestLists(DrawTable& table, std::span<const Crown> crowns) {
    if (crowns.empty())
        return;
    constexpr int side = 128, stride = side + 1;
    std::array<uint32_t, stride * stride> integral{};
    for (Crown c : crowns) {
        int x = (c.position >> 9) & 127, z = c.position >> 25;
        ++integral[(z + 1) * stride + x + 1];
    }
    for (int z = 1; z <= side; z++)
        for (int x = 1; x <= side; x++) {
            int i = z * stride + x;
            integral[i] += integral[i - 1] + integral[i - stride] - integral[i - stride - 1];
        }
    auto fit = [&](int bin, int radius) {
        // Cells are 512 x 0.375 m. Allow a partial cell on either side.
        int span = (2 * radius + 191) / 192 + 1;
        auto& limit = table.draws[bin].capacity;
        for (int z = span; z <= side; z++)
            for (int x = span; x <= side; x++) {
                int i = z * stride + x;
                auto count = integral[i] + integral[i - span * stride - span] - integral[i - span] -
                             integral[i - span * stride];
                limit = std::max(limit, count);
            }
    };
    // Margin over the 6,500 / 460 / 87 metre tree cutoffs covers curvature.
    fit(farTree, 6800);
    fit(farTree + 1, 620);
    fit(farTree + 2, 165);
    // Shadow groups stop at 6,900 m. The largest group radius is 232 m.
    fit(passBatches + farTree, 7200);
}
} // namespace

uint32_t recipe(uint64_t id) {
    // Version one of the facade recipe. This key never includes the LOD,
    // the tile that supplied the building, or its index in a batch.
    uint64_t z = id + 0x9e3779b97f4a7c15ULL;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return uint32_t(z ^ (z >> 31));
}

District loadDistrict(const fs::path& root, Terrain terrain, bool forests) {
    District out{};
    auto& table = out.table;
    constexpr const char* charts[]{"", "bay", "swiss", "fuji"};
    uint32_t largest = 0;
    for (unsigned i = 1; i < 4; i++) {
        auto& range = table.region[i];
        range.first = uint32_t(out.groups.size());
        if ((i == 1 && terrain.bay.empty()) || (i == 2 && terrain.heights.empty()) ||
            (i == 3 && !terrain.pages))
            continue;
        if (i == 1 && fs::exists(root / "bay.buildings.bin"))
            addBuildings(root / "bay.buildings.bin", terrain, out);
        range.buildings = uint32_t(out.groups.size()) - range.first;
        range.firstTree = uint32_t(out.trees.size());
        if (forests) {
            if (i == 1)
                addGarden(out);
            addTrees(root / (std::string(charts[i]) + ".trees.bin"), out);
            if (i == 1)
                addTrees(root / "bay.street-trees.bin", out, true);
            range.crowns = uint32_t(out.trees.size()) - range.firstTree;
            sizeForestLists(table, std::span{out.trees}.subspan(range.firstTree));
        }
        largest = std::max(largest, range.crowns);
        range.trees = uint32_t(out.groups.size()) - range.first - range.buildings;
    }
    auto& draws = table.draws;
    draws[0].capacity = uint32_t(out.buildings.size());
    draws[0].vertices = 30;
    for (unsigned i = 1; i < farTree; i++)
        draws[i].vertices = shapes[i] * 9 - 6;
    draws[1].vertices = 42; // gabled four-corner roof and two end caps
    draws[15].vertices = 150;
    for (const auto& b : out.buildings) {
        if (b.equipment.z > 1.7f)
            ++draws[15].capacity;
        if (b.equipment.z > 2.5f)
            ++draws[passBatches + 15].capacity;
    }
    draws[farTree].vertices = 6;
    // tree.vert shares the silhouette and 16 limbs with the close mesh.
    // branches.glsl adds ten rings, eight roots and sixteen branch groups.
    constexpr uint32_t boughs = 1 + 16;
    draws[farTree + 1].vertices = 6 * boughs;
    draws[farTree + 2].vertices = 6 * (boughs + 10 * 12 + 8 * 6 + 16 * 54);
    for (unsigned i = 0; i < draws.size(); i++) {
        auto& b = draws[i];
        if (i >= passBatches) {
            b.vertices = draws[i - passBatches].vertices;
            if (i > passBatches && i < passBatches + farTree)
                b.capacity = draws[i - passBatches].capacity;
        }
        b.firstVertex = i << 14;
        b.start = table.capacity;
        table.capacity += b.capacity;
        b.mask = table.maskWords;
        bool forest = i % passBatches >= farTree && i % passBatches < 15;
        if (b.capacity)
            b.words = ((forest ? largest : uint32_t(out.buildings.size())) + 31) / 32;
        table.maskWords += b.words;
    }
    table.maxTrees = largest;
    return out;
}

void frameShadow(Frame& f, bool available, float datum, bool closeMap) {
    auto beam = f.beamDirection();
    bool mountain = f.site.w == 2 || f.site.w==3;
    if (!available || f.shadow.w <= 0 || f.site.w == 0 || beam.y < (mountain ? .16f : .055f) ||
        f.eye.y > 5500.f || (mountain && (f.surfaceOrigin.w < 0 || f.eye.y - datum > 2800.f))) {
        f.shadow = {};
        return;
    }
    // Project along the beam onto a fixed horizontal datum. Snapping the
    // origin to a texel keeps a stationary edge still during lateral flight.
    float width = mountain ? 3072.f : 3072.f * (1.f + float(smooth(445., 1370., f.eye.y)));
    // Keep the metre grid when the atlas changes layout. Fade the outer
    // extent after the close pass has gone, so the same points cast onto
    // the same texels on both sides of the switch. shadow.w in (0,1]
    // stores this extent. Above 1 it stores 1 + close visibility weight.
    float focus = 0, extent = 1;
    constexpr float ratio = float(shadowAtlas::farSide) / shadowSize;
    if (closeMap && f.celestial.z == 0.f) {
        float agl = std::max(.0f, f.eye.y - datum);
        float cloud = f.stream.w * f.weather.x *
                      float(1. - smooth(f.weather.y, f.weather.y + std::max(1.f, f.weather.z), f.eye.y));
        focus = float((1. - smooth(105., 190., agl)) * smooth(.08, .17, beam.y) *
                      (1. - smooth(.71, .88, cloud)));
        if (focus < .001f)
            focus = 0;
        float cropped = float((1. - smooth(190., 295., agl)) * smooth(.055, .08, beam.y) *
                              (1. - smooth(.88, .96, cloud)));
        extent = std::lerp(1.f, ratio, cropped);
        // Follow the eye on a bridge or above a rooftop, the ground under
        // a descending camera.
        datum += focus * agl * .74f * float(1. - smooth(.1, .85, -f.forwardTime.y));
    }
    float unit = width / shadowSize;
    auto center = [&](float p, float d) { return std::round((p + width * extent * .27f * d) / unit) * unit; };
    f.shadow = {center(f.site.x - datum * beam.x / beam.y, f.forwardTime.x),
                center(f.site.y - datum * beam.z / beam.y, f.forwardTime.z),
                1.f / (focus > 0 ? width * ratio : width), focus > 0 ? 1.f + focus : extent};
}
} // namespace frog
