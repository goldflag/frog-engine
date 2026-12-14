#include "manhattan_survey.hpp"
#include "city_landmarks.hpp"
#include "distant.hpp"
#include "park_survey.hpp"
#include "regions.hpp"
#include "vector_internal.hpp"

#include <fstream>

namespace frog {
namespace {
using Bytes = std::span<const uint8_t>;
struct Cursor {
    Bytes data;
    Bytes take(size_t n) {
        if (n > data.size())
            throw std::runtime_error("Short Manhattan survey record");
        auto result = data.first(n);
        data = data.subspan(n);
        return result;
    }
    unsigned byte() { return take(1)[0]; }
    unsigned word() {
        auto b = take(2);
        return b[0] | (b[1] << 8);
    }
    uint32_t value() {
        uint32_t a = word();
        return a | (word() << 16);
    }
};
} // namespace

bool ManhattanSurvey::load(const std::filesystem::path& file) {
    index.clear();
    body.clear();
    std::ifstream in(file, std::ios::binary);
    std::array<uint8_t, 16> header{};
    if (!in.read(reinterpret_cast<char*>(header.data()), header.size()))
        return false;
    Cursor head{header};
    if (head.value() != 0x32534d46) // FMS2
        return false;
    uint32_t pages = head.value(), bytes = head.value(), digest = head.value();
    if (!pages || pages > 96 || bytes > 8u << 20)
        return false;
    std::vector<uint8_t> payload(bytes);
    if (!in.read(reinterpret_cast<char*>(payload.data()), bytes) ||
        in.peek() != std::char_traits<char>::eof())
        return false;
    uint32_t hash = 2166136261u;
    for (auto b : payload)
        hash = (hash ^ b) * 16777619u;
    if (hash != digest)
        return false;
    Cursor read{payload};
    std::vector<Page> table;
    for (uint32_t i = 0; i < pages; ++i) {
        if (read.data.size() < 9)
            return false;
        TileKey key{int(read.byte()), int(read.word()), int(read.word())};
        auto n = read.value();
        bool nearby = key.z == 13 ? key.x >= 2411 && key.x <= 2415 && key.y >= 3074 && key.y <= 3081
                                  : VectorTree::censusPage(key);
        if (!nearby || !n || n > 1024 * 1024 || n > read.data.size() ||
            std::any_of(table.begin(), table.end(), [&](const Page& p) { return p.key == key; }))
            return false;
        table.push_back({key, uint32_t(bytes - read.data.size()), n});
        read.take(n);
    }
    if (!read.data.empty())
        return false;
    index.swap(table);
    body.swap(payload);
    return true;
}

std::span<const uint8_t> ManhattanSurvey::page(TileKey key) const {
    if (key.z == 14 || key.z == 13)
        for (auto& p : index)
            if (p.key == key)
                return Bytes(body).subspan(p.offset, p.bytes);
    return {};
}

namespace vector_tile {
namespace {
// A worker-only overlap mask. Sample at 0.9 by 1.8 metres with the map
// provider's 64/4096 apron. Comparing area instead of parcel centres
// handles courtyard buildings and several wings grouped as one feature.
constexpr int cols = (side + 16) * 4, rows = (side + 16) * 2;

struct Storey {
    float bottom, top;
    Polygon outline;
};

Storey readStorey(Cursor& read, unsigned apex, bool bottom) {
    auto low = read.word(), high = read.word(), rings = read.byte();
    if (!rings || rings > 16 || !high || high > apex || low >= high || bottom != (low == 0))
        throw std::runtime_error("Invalid Manhattan roof section");
    Storey s{low * .1f, high * .1f, {}};
    auto coord = [&] { return side * (.5 + int16_t(read.word()) / 49152.); };
    auto& p = s.outline;
    while (rings--) {
        unsigned n = read.byte();
        if (n < 3 || p.vertices.size() + n > 128)
            throw std::runtime_error("Invalid Manhattan roof outline");
        for (unsigned j = 0; j < n; ++j)
            p.vertices.push_back({coord(), coord()});
        p.ends.push_back(p.vertices.size());
    }
    return s;
}

// Low three bits hold the construction period. Bits three and four
// distinguish residential, other/mixed and unclassified parcels.
unsigned readUse(Cursor& read) {
    auto code = read.byte();
    if ((code & 7u) == 0 || (code & 7u) == 7u || code >= 24u)
        throw std::runtime_error("Invalid Manhattan land use");
    return code;
}

// The city reports construction period and land use. Share one inferred
// palette and one window seed across all the terraces of a building.
architecture::Material finish(unsigned era, uint32_t seed, float height, float area) {
    using namespace architecture;
    constexpr Sample brownstone[]{{0x805646, Brick}, {0x955847, Brick}, {0xb38e6f, Brick},
                                  {0xad7861, Brick}, {0x704d3e, Brick}, {0xc1ac90, Limestone},
                                  {0xa0664e, Brick}, {0x8c5749, Brick}};
    constexpr Sample masonry[]{{0xd3c8ac, Limestone}, {0xb9a68f, Brick},    {0xd1c7b4, Limestone},
                               {0xc8b590, Brick},     {0xb4967b, Brick},    {0xe3dbca, Limestone},
                               {0xa58b71, Brick},     {0xc4b7a4, Limestone}};
    constexpr Sample postwar[]{{0xa18472, Brick}, {0x8c6f5a, Brick}, {0xc3bbb0, Concrete},
                               {0x946b59, Brick}, {0xc4b296, Brick}, {0xacaaa2, Concrete},
                               {0x9e7a63, Brick}, {0xb3a394, Brick}};
    unsigned choice = (seed >> 9) & 7u, roll = recipe(seed) % 100u;
    bool home = (era & 8u) || (era < 8u && area < 355 && height < 15.5f);
    era &= 7u;
    bool industrial = !home && area > 1450 && height < 11.f;
    // High postwar offices use metal and glass more often than apartment
    // courts of the same vintage. Preserve the residential land-use bit.
    unsigned chance = era == 4 ? 32 : era == 5 ? 61 : era == 6 ? 80 : era == 1 ? 28 : 0;
    if (home && era == 4)
        chance = 6;
    else if (!home && era >= 4 && height > 122.f)
        chance = era == 6 ? 93 : 85;
    else if (!home && era == 4 && height > 65.f)
        chance = 55;
    bool glass = !industrial && height > 22 && roll < chance && (height > 62 || (seed & 32u));
    Sample surface = height > 39 ? masonry[choice] : brownstone[choice];
    // Interwar walk-ups and mid-rise apartment courts often have red
    // brick street walls. Save the lighter office palette for taller shafts.
    if (era == 3 && (height > 31.f || (height > 24.f && area > 1100.f)))
        surface = masonry[choice];
    if (era >= 4)
        surface = postwar[choice];
    if (industrial || glass || (era >= 5 && height > 54)) {
        surface = swatch(EastAsia, choice);
        if (glass)
            surface.wall = Glazing;
        if (industrial)
            surface.wall = Metal;
    }
    Roof roof = (seed & 0x400u) ? Gravel : Membrane;
    if ((seed & 7u) == 0)
        roof = Pale;
    unsigned flags = (unsigned(home) << 24) | (unsigned(industrial) << 25) | (unsigned(glass) << 26);
    unsigned code = unsigned(NewYork) | (unsigned(surface.wall) << 4) | (unsigned(roof) << 7);
    if (height >= 24.f)
        code |= SurveyWall{era, height}.packed();
    return {surface.color | flags, code};
}

struct Site {
    double x, z, c, s, width, depth, low;
    bool replaces(Point p, float height) const {
        double u = p.x - x, v = p.z - z;
        return height >= low && std::abs(u * c + v * s) < width && std::abs(v * c - u * s) < depth;
    }
};

std::vector<Site> siteMasks(const VectorTile& out, bool distant) {
    std::vector<Site> sites;
    double parallel = radius * std::cos(out.origin.lat * rad) * rad;
    for (auto& mark : cityLandmarks()) {
        if (distant && !ManhattanSurvey::landmark(mark))
            continue;
        double x = (mark.at.lon - out.origin.lon) * parallel;
        double z = (out.origin.lat - mark.at.lat) * radius * rad;
        if (std::max(std::abs(x), std::abs(z)) > out.span * .75)
            continue;
        sites.push_back({x, z, std::cos(mark.angle * rad), std::sin(mark.angle * rad), mark.east, mark.south,
                         mark.minHeight});
    }
    return sites;
}
} // namespace

bool TileBuilder::surveyFootprint(const Polygon& p, bool stamp) {
    double first = side + 8, last = -8;
    for (auto q : p.ring(0)) {
        first = std::min(first, q.y);
        last = std::max(last, q.y);
    }
    auto rowIndex = [](double y) { return std::clamp(int(std::round((y + 8) * 2)), 0, rows); };
    int from = rowIndex(first), to = rowIndex(last);
    int samples = stamp ? to - from : std::min(9, to - from);
    int inside = 0, size = 0;
    charge(p.vertices.size() * samples);
    for (int i = 0; i < samples; ++i) {
        int j = from + ((2 * i + 1) * (to - from)) / (2 * samples);
        double y = (j + .5) * .5 - 8;
        row.clear();
        for (size_t r = 0; r < p.ends.size(); ++r) {
            auto ring = p.ring(r);
            Vertex a = ring.back();
            for (Vertex b : ring) {
                if ((a.y > y) != (b.y > y))
                    row.push_back(float(a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y)));
                a = b;
            }
        }
        std::sort(row.begin(), row.end());
        auto index = [](float x) { return std::clamp(int(std::round((x + 8) * 4)), 0, cols); };
        for (size_t k = 1; k < row.size(); k += 2) {
            int x0 = index(row[k - 1]), x1 = index(row[k]);
            auto begin = lots.data() + j * cols;
            charge(x1 - x0);
            if (stamp)
                std::fill(begin + x0, begin + x1, 1);
            else {
                size += x1 - x0;
                inside += int(std::count(begin + x0, begin + x1, uint8_t(1)));
            }
        }
    }
    // A narrow fragment from a mapped spire or split parcel may
    // straddle every sample row. Check its centre as well.
    if (!stamp && size < 6) {
        Vertex center{};
        auto ring = p.ring(0);
        for (auto v : ring) {
            center.x += v.x;
            center.y += v.y;
        }
        int x = int((center.x / ring.size() + 8) * 4), y = int((center.y / ring.size() + 8) * 2);
        if (x >= 1 && x < cols - 1 && y >= 1 && y < rows - 1) {
            int q = y * cols + x;
            if (lots[q] || lots[q - 1] + lots[q + 1] + lots[q - cols] + lots[q + cols] >= 1)
                return true;
        }
    }
    return size && inside * 5 >= size * 2;
}

void TileBuilder::survey(std::span<const uint8_t> bytes) {
    // Omit entire lots crossing a custom site's exclusion. The normal
    // landmark replacement step still keeps any permitted low podiums.
    auto sites = siteMasks(out, false);
    double parallel = radius * std::cos(out.origin.lat * rad) * rad;
    Cursor read{bytes};
    unsigned trees = read.word();
    if (trees > 8192)
        throw std::runtime_error("Excessive Manhattan street tree count");
    streetCrowns = read.take(7 * trees);
    lots.resize(cols * rows);
    std::vector<Storey> levels;
    Attributes wall{};
    wall.layer = Layer::buildings;
    while (!read.data.empty()) {
        unsigned id = read.value(), era = readUse(read), n = read.byte(), apex = read.word();
        if (!id || id > 100000 || n > 60 || !apex || apex > 5500)
            throw std::runtime_error("Invalid Manhattan building record");
        Float4 plant{};
        if (n > 1) {
            auto coord = [&] { return side * (.5 + int16_t(read.word()) / 49152.); };
            Point point = local({coord(), coord()});
            unsigned clear = read.byte();
            if (clear > 135)
                throw std::runtime_error("Invalid Manhattan service clearance");
            if (clear)
                plant = {point.x, point.z, clear * .1f, 0};
        }
        levels.clear();
        for (unsigned i = 0; i < std::max(1u, n); ++i)
            levels.push_back(readStorey(read, apex, i == 0));
        auto& foot = levels.front().outline;
        auto shell = foot.ring(0);
        Vertex lo = shell[0], hi = lo;
        for (auto p : shell) {
            lo.x = std::min(lo.x, p.x);
            lo.y = std::min(lo.y, p.y);
            hi.x = std::max(hi.x, p.x);
            hi.y = std::max(hi.y, p.y);
        }
        Point at = local({(lo.x + hi.x) * .5, (lo.y + hi.y) * .5});
        if (ParkSurvey::contains(
                {out.origin.lat - at.z / (radius * rad), out.origin.lon + at.x / parallel, 0.}))
            continue;
        auto excluded = [&](Point p, float h) {
            return std::any_of(sites.begin(), sites.end(), [&](const Site& s) { return s.replaces(p, h); });
        };
        float height = apex * .1f;
        if (excluded(at, height))
            continue;
        auto seed = recipe(0x4e59430000000000ull | id);
        if (!n) {
            // A neighbour owns the geometry. Keep its contact print and
            // prevent the buffered map feature reappearing on this side.
            Building ghost{};
            ghost.center.y = levels[0].top;
            ghost.seed = seed;
            surveyFootprint(foot, true);
            polygon(wall, foot, &ghost);
            continue;
        }
        auto first = out.buildings.size(), point = out.points.size(), roof = out.triangles.size();
        float footprint = float(area(shell) * metresPerPixel() * metresPerPixel());
        auto material = finish(era, seed, height, footprint);
        bool accepted = true;
        for (unsigned i = 0; i < n; ++i) {
            auto& level = levels[i];
            wall.minimum = level.bottom;
            wall.height = level.top;
            building(wall, level.outline, true);
            if (out.buildings.size() != first + i + 1) {
                accepted = false;
                break;
            }
            auto& b = out.buildings.back();
            if (excluded({b.center.x, b.center.z}, b.center.y)) {
                accepted = false;
                break;
            }
            if (!i)
                at = {b.center.x, b.center.z};
            b.seed = seed;
            b.paint = material.paint;
            unsigned code = material.code;
            if (i) {
                b.equipment = {at.x, at.z, -1.f, 0};
                // Short stair and plant enclosures break the apartment
                // window grid at the roofline. Keep the parent cap finish.
                if (level.bottom > .48f * height && level.top - level.bottom < 6.4f &&
                    4.f * b.axes.z * b.axes.w < std::min(195.f, .21f * footprint)) {
                    b.paint = 0x02000000u | ((seed & 128u) ? 0x9c9588u : 0x898a87u);
                    code = (code & ~0x70u) | (unsigned(architecture::Metal) << 4);
                }
                // Taller interwar offices carry stone piers past each
                // floor slab. Reserve complete boxes in the normal city
                // draw. Intricate returns keep just the shaded relief.
                auto facade = architecture::SurveyWall::unpack(code);
                if (facade.period == 3 && facade.height >= 154.f && level.top > height * .48f &&
                    !(b.paint & 0x03000000u) && ((code >> 4) & 7u) == architecture::Brick &&
                    b.count <= architecture::SurveyWall::maxPierEdges) {
                    facade.pilasters = true;
                    code = (code & 4095u) | facade.packed();
                    unsigned vertices = b.count * (9 + architecture::SurveyWall::pierVertices);
                    while (shapes[b.bin] * 9 < vertices)
                        ++b.bin;
                    b.center.w += .72f;
                }
                // The uppermost flat cap can take a condenser or antenna.
                // xy remains the common terrain anchor. Only use the centre
                // when the footprint certifies a clear disc there.
                if (height >= 24.f && level.top >= height - .05f && std::min(b.axes.z, b.axes.w) > 2.9f) {
                    Point center{b.center.x, b.center.z};
                    auto cap = equipment(out.points.data() + b.first, out.triangles.data() + b.roof, b.count,
                                         center);
                    if (cap.z >= 2.7f && cap.x == center.x && cap.y == center.z) {
                        b.equipment.z = -cap.z;
                        b.center.w += 5.6f;
                    }
                }
            } else {
                if (n == 1 && b.center.y > 4 && b.axes.z > 2 && b.axes.w > 2)
                    plant =
                        equipment(out.points.data() + b.first, out.triangles.data() + b.roof, b.count, at);
                if (plant.z > 1.7f && (plant.z >= 3.5f || (seed & 3u))) {
                    b.equipment = plant;
                    b.center.w += std::max(5.6f, b.equipment.z * .28f);
                }
            }
            b.equipment.w = float(code);
            confidence.back() = 8;
            out.identities.back() = 0x4e59430000000000ull | (uint64_t(id) << 8) | i;
        }
        if (!accepted) {
            // Never leave detached terraces when one contour fails.
            out.buildings.resize(first);
            out.identities.resize(first);
            confidence.resize(first);
            out.points.resize(point);
            out.triangles.resize(roof);
            continue;
        }
        if (out.buildings.size() > maxVectorBuildings || out.points.size() > maxVectorPoints ||
            out.triangles.size() > maxVectorIndices)
            throw std::runtime_error("Manhattan page too dense");
        surveyFootprint(foot, true);
        for (unsigned i = 0; i < n; ++i)
            polygon(wall, levels[i].outline, &out.buildings[first + i]);
    }
}

// The census dates and the map do not coincide. Discard conflicts at
// the reported location, without sliding a trunk along a block or
// plugging a gap left for a crossing, loading bay or storefront.
void TileBuilder::finishSurveyTrees() {
    constexpr int width = side;
    std::vector<uint16_t> occupied(width * width);
    auto cell = [](int v) { return std::clamp(v, 0, width - 1); };
    for (size_t j = 0; j < out.trees.size(); ++j) {
        auto p = out.trees[j].center;
        int x = cell(int((.5 + p.x / out.span) * width));
        int y = cell(int((.5 + p.z / out.span) * width));
        occupied[y * width + x] = uint16_t(j + 1);
    }
    // The nearest street image favours carriageways over footpaths.
    // Index the candidate trunks once, then test the complete line set.
    struct Trunk {
        float x, y;
        unsigned previous, key, h, radius, form;
    };
    constexpr int bins = side / 4;
    std::array<unsigned, bins * bins> heads{};
    auto bin = [](float v) { return std::clamp(int(v * .25f), 0, bins - 1); };
    std::vector<Trunk> trunks;
    trunks.reserve(streetCrowns.size() / 7);
    Cursor read{streetCrowns};
    while (!read.data.empty()) {
        unsigned u = read.word(), v = read.word(), h = read.byte(), r = read.byte(), form = read.byte();
        if (h < 10 || h > 120 || !r || r > 63 || form > 11)
            continue;
        float x = (u + .5f) / 128.f, y = (v + .5f) / 128.f;
        auto& head = heads[bin(y) * bins + bin(x)];
        trunks.push_back({x, y, head, (u << 16) | v, h, r, form});
        head = unsigned(trunks.size());
    }
    float unit = float(metresPerPixel());
    int work = 2000000;
    auto pos = [](unsigned v) { return float(v & 65535u) / 64.f - 128.f; };
    for (auto line : out.streets) {
        float u = pos(line.a), v = pos(line.a >> 16), x = pos(line.b), y = pos(line.b >> 16);
        float dx = x - u, dy = y - v;
        float half = float(line.traits & 4095u) * .005f;
        float margin = (half + .70f) / unit;
        int i0 = bin(std::min(u, x) - margin), i1 = bin(std::max(u, x) + margin);
        int j0 = bin(std::min(v, y) - margin), j1 = bin(std::max(v, y) + margin);
        work -= (i1 - i0 + 1) * (j1 - j0 + 1);
        if (work < 0)
            return;
        float inv = 1.f / std::max(.000001f, dx * dx + dy * dy);
        for (int j = j0; j <= j1; ++j)
            for (int i = i0; i <= i1; ++i)
                for (auto k = heads[j * bins + i]; k; k = trunks[k - 1].previous) {
                    if (--work < 0)
                        return;
                    auto& tree = trunks[k - 1];
                    float a = tree.x - u, b = tree.y - v;
                    float t = std::clamp((a * dx + b * dy) * inv, 0.f, 1.f);
                    a -= t * dx;
                    b -= t * dy;
                    float clear = half >= 1.35f ? margin : (half + .06f + .01f * tree.radius) / unit;
                    if (a * a + b * b < clear * clear)
                        tree.h = 0;
                }
    }
    double parallel = radius * std::cos(out.origin.lat * rad) * rad;
    for (auto& tree : trunks) {
        if (!tree.h || out.trees.size() >= maxVectorTrees)
            continue;
        float x = tree.x, y = tree.y;
        int a = int(x), b = int(y), i = b * width + a;
        if (occupied[i] || contact[i] || out.ground[4 * i + 1] > 24 || out.ground[4 * i] > 190)
            continue;
        Point p = local({x, y});
        if (ParkSurvey::contains(
                {out.origin.lat - p.z / (radius * rad), out.origin.lon + p.x / parallel, 0.}))
            continue;
        bool reject = false;
        for (int row = cell(b - 1); row <= cell(b + 1) && !reject; ++row) {
            for (int col = cell(a - 1); col <= cell(a + 1); ++col) {
                int j = row * width + col;
                if (out.surface[j] >> 21) {
                    float dx = std::max(0.f, std::abs(x - (col + .5f)) - .5f) * unit;
                    float dy = std::max(0.f, std::abs(y - (row + .5f)) - .5f) * unit;
                    if (dx * dx + dy * dy < 1.6f * 1.6f) {
                        reject = true;
                        break;
                    }
                }
                if (occupied[j]) {
                    auto q = out.trees[occupied[j] - 1].center;
                    if (std::hypot(q.x - p.x, q.z - p.z) < 2.85f) {
                        reject = true;
                        break;
                    }
                }
            }
        }
        if (reject)
            continue;
        uint32_t seed = recipe((uint64_t(out.key.x) << 48) | (uint64_t(out.key.y) << 32) | tree.key);
        uint32_t species = ((tree.form & 7u) << 10) | (tree.form >= 8 ? 256u : 0u);
        uint32_t traits =
            (seed & 0xfff80000u) | (tree.radius << 13) | species | VectorTree::curbside | tree.h;
        out.trees.push_back({p, traits});
        occupied[i] = uint16_t(out.trees.size());
    }
}
} // namespace vector_tile

bool ManhattanSurvey::landmark(const Sight& site) {
    return site.city == "New York" && site.at.alt >= 80 && !site.crossing && !site.lake;
}

void ManhattanSurvey::skyline(VectorTile& tile, Bytes bytes) {
    using namespace vector_tile;
    if (bytes.empty() || tile.key.z != 13 || tile.span <= 0)
        return;
    auto sites = siteMasks(tile, true);
    auto excluded = [&](Point p, float height) {
        return std::any_of(sites.begin(), sites.end(), [&](const Site& s) { return s.replaces(p, height); });
    };
    Cursor read{bytes};
    std::vector<Building> towers;
    // Keep the ordinary page intact if a record is truncated or invalid.
    try {
        unsigned total = 0;
        while (!read.data.empty()) {
            unsigned id = read.value(), era = readUse(read);
            auto coord = [&] { return .1f * int16_t(read.word()); };
            Point anchor{coord(), coord()};
            float angle = .0001f * int16_t(read.word());
            unsigned n = read.byte();
            total += n;
            if (!id || id > 100000 || !n || n > 2 || total > 1536 ||
                std::max(std::abs(anchor.x), std::abs(anchor.z)) > tile.span * .6)
                return;
            uint32_t seed = recipe(0x4e59430000000000ull | id);
            auto first = towers.size();
            float base = -5.f;
            bool replace = false;
            for (unsigned i = 0; i < n; ++i) {
                float x = coord(), z = coord(), w = .1f * read.word(), d = .1f * read.word();
                float top = .1f * read.word();
                if (std::max(std::abs(x), std::abs(z)) > tile.span * .6 || std::min(w, d) < 1.f ||
                    std::max(w, d) > 550.f || top <= std::max(base, 0.f) || top > 550.f)
                    return;
                float bound = std::hypot(w, d, .5f * (top - base));
                towers.push_back({{x, top, z, bound},
                                  {std::cos(angle), std::sin(angle), w, d},
                                  0,
                                  0,
                                  0,
                                  0,
                                  seed,
                                  0,
                                  base,
                                  0,
                                  {anchor.x, anchor.z, -1.f, 0.f}});
                replace |= excluded({x, z}, top);
                base = top;
            }
            if (replace || excluded(anchor, base)) {
                towers.resize(first);
                continue;
            }
            auto axes = towers[first].axes;
            auto mat = finish(era, seed, base, 4.f * axes.z * axes.w);
            for (size_t i = first; i < towers.size(); ++i) {
                towers[i].paint = mat.paint;
                towers[i].equipment.w = float(mat.code);
            }
        }
    } catch (const std::runtime_error&) {
        return;
    }
    // Coarse blocks whose centres lie in a measured shaft would otherwise
    // grow through its podium. Stamp occupied cells once on the worker.
    constexpr int width = 512;
    std::vector<uint8_t> mask(width * width);
    float step = float(tile.span) / width;
    auto cell = [&](float x) { return std::clamp(int(x / step + width * .5f), 0, width - 1); };
    for (const auto& b : towers) {
        auto a = b.axes;
        float r = std::hypot(a.z, a.w) + step;
        for (int y = cell(b.center.z - r); y <= cell(b.center.z + r); ++y) {
            float v = (y + .5f - width * .5f) * step - b.center.z;
            for (int x = cell(b.center.x - r); x <= cell(b.center.x + r); ++x) {
                float u = (x + .5f - width * .5f) * step - b.center.x;
                if (std::abs(u * a.x + v * a.y) <= a.z + .5f * step &&
                    std::abs(v * a.x - u * a.y) <= a.w + .5f * step)
                    mask[y * width + x] = 1;
            }
        }
    }
    auto& blocks = tile.buildings;
    std::erase_if(blocks, [&](const Building& b) {
        return mask[cell(b.center.z) * width + cell(b.center.x)] ||
               excluded({b.center.x, b.center.z}, b.center.y);
    });
    size_t space = distantLimit - towers.size();
    if (blocks.size() > space) {
        auto score = [](const Building& b) { return b.center.y * (b.axes.z + b.axes.w); };
        std::nth_element(blocks.begin(), blocks.begin() + space, blocks.end(),
                         [&](const Building& a, const Building& b) {
                             return score(a) != score(b) ? score(a) > score(b) : a.seed < b.seed;
                         });
        blocks.resize(space);
    }
    blocks.insert(blocks.end(), towers.begin(), towers.end());
    tile.surveyedSkyline = true;
}
} // namespace frog
