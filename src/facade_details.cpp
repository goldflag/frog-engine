#include "facade_details.hpp"
#include "city_stream.hpp"
#include "bay_fronts.hpp"
#include "regions.hpp"
#include "shop_signs.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace frog {
namespace {
// The vertex shader shears cloth down towards the street and stringers
// along their run. Sign flags select the artwork, never a real tenant.
enum Material : uint32_t {
    Stone = 16,
    Metal,
    Cloth,
    Sign,
    Entrance,
    Iron,
    Stringer,
    ShopGlass,
    Timber,
    Shutter,
    Moulding,
    Scroll,
    Foliage,
    Condenser,
    BayGlass,
    BayTrim,
    Siding,
    Garage,
    Sash,
    Pediment,
    StairRail,
    Frieze,
    StairCheek,
    Apron,
    AwningSide,
    Soffit,
    StallRiser,
    CafeFurniture,
    Menu,
    Sconce,
    Lantern,
    Noren,
    EnamelLamp
};
constexpr uint32_t display = 1u << 30, vertical = 1u << 29, ascending = 1u << 31;
constexpr uint32_t doorPanel = 1u << 31, arcade = 1u << 30;
constexpr uint32_t iron = 0x37383a, zinc = 0x878989, pale = 0xd6cbb7;
constexpr float embed = .028f;
constexpr float reach = 215, refresh = 40;
constexpr int cells = 16;
constexpr float pitch = 40, extentM = cells * pitch * .5f;
constexpr uint32_t noPanel = ~0u;
constexpr size_t lotLimit = 3072, pointLimit = 24576, panelLimit = 12288, roadLimit = 4096;

Point operator+(Point a, Point b) {
    return {a.x + b.x, a.z + b.z};
}
Point operator-(Point a, Point b) {
    return {a.x - b.x, a.z - b.z};
}
Point operator*(Point a, float s) {
    return {a.x * s, a.z * s};
}
float dot(Point a, Point b) {
    return a.x * b.x + a.z * b.z;
}
float squared(Point a) {
    return dot(a, a);
}
Point normal(Point a) {
    return {a.z, -a.x};
}
Point min2(Point a, Point b) {
    return {std::min(a.x, b.x), std::min(a.z, b.z)};
}
Point max2(Point a, Point b) {
    return {std::max(a.x, b.x), std::max(a.z, b.z)};
}
float square(float t) {
    return t * t;
}
float fraction(uint32_t seed) {
    return float(seed & 255u) / 255.f;
}
float distance2(Point p, Point a, Point b) {
    auto u = b - a;
    return squared(p - a - u * std::clamp(dot(p - a, u) / std::max(.000001f, squared(u)), 0.f, 1.f));
}

using enum architecture::Region;
struct Character {
    architecture::Region style;
    bool lights{}, chalet{}, bayHouse{};
};
Character character(Geo g, const Building& b) {
    auto near = [&](double lat, double lon, double dy, double dx) {
        return std::abs(g.lat - lat) < dy && std::abs(g.lon - lon) < dx;
    };
    auto region = architecture::regionOf(b);
    if (region == General && !b.equipment.w)
        region = architecture::locate(g).region;
    if (region == NewYork) {
        // The narrow advertising corridor runs diagonally across Midtown.
        double x = (g.lon + 73.98535) * 84300., y = (g.lat - 40.758) * 111200.;
        return {NewYork, std::abs(x + .39 * y) < 95. && std::abs(y) < 325.};
    }
    if (region == Japan) {
        bool lights = near(35.6595, 139.7005, .002, .0027) || near(35.6997, 139.7717, .0035, .0024) ||
                      near(35.693, 139.702, .003, .004);
        return {Japan, lights};
    }
    bool low = b.center.y - b.floor < 17.f && !(b.paint & 0x06000000u);
    bool chalet = low && region == Alpine;
    bool bay = low && region == California && near(37.766, -122.44, .065, .074);
    return {region, false, chalet, bay};
}

// Keep these divisions identical to city.vert and objects.frag. A clipped
// final opening still belongs to the unscaled grid starting at vertex zero.
struct Layout {
    bool home, factory, glass, gable, period;
    float eaves, bay, rise, opening;
    int floors;
    explicit Layout(const Building& b) {
        home = b.paint & 0x01000000u;
        factory = b.paint & 0x02000000u;
        glass = b.paint & 0x04000000u;
        period = (b.paint & 0x30000000u) && !glass && !factory;
        gable = architecture::gabled(b);
        eaves = b.center.y - b.floor - architecture::roofRise(b);
        auto survey = architecture::SurveyWall::unpack(uint32_t(b.equipment.w));
        float height = survey.period ? survey.height : eaves;
        float nominal = home                 ? 3.05f
                        : factory            ? 5.3f
                        : survey.period == 3 ? 3.58f
                        : survey.period >= 5 ? 4.f
                                             : 3.73f;
        float count = std::max(1.f, std::floor(height / nominal + .5f));
        rise = std::max(1.9f, height / count);
        floors = std::max(1, int(std::floor(eaves / rise + .5f)));
        bay = glass ? 1.27f + .63f * fraction(b.seed) : (home ? 2.48f : 2.15f) + .78f * fraction(b.seed);
        bool wide = architecture::wideBay(architecture::regionOf(b), architecture::wallOf(b), b.seed, height);
        opening = home ? .275f : wide ? .457f : .325f;
        if (home && period && architecture::regionOf(b) == Britain &&
            architecture::wallOf(b) == architecture::Brick)
            opening = .198f;
        if (home && architecture::regionOf(b) == NorthAmerica &&
            architecture::wallOf(b) == architecture::Siding)
            opening = .181f;
    }
};

struct Road {
    Point a, b;
    float half;
    bool retail;
};
struct Lot {
    uint32_t parent, first, count;
    Point lo, hi;
    Character area;
    Building building;
};
struct Panel {
    Point start, tangent; // tile local
    float width;
    uint32_t lot, seed;
    int bays;
    bool left, right;
    uint8_t word;
    float inset;
    float depth = -1; // Lazy, immutable clearance test
    bool street = false, dining = false;
    bool retail = false, secondary = false;
    float ground{};
    int terrace = -1;
    uint8_t omitLeft{}, omitRight{};

    // Never change the panel used for distance sorting and visibility.
    // Cut on whole bays to retain all existing window coordinates.
    Panel fitted(float pitch) const {
        Panel result = *this;
        result.start = start + tangent * (omitLeft * pitch);
        result.bays -= omitLeft + omitRight;
        result.width = omitRight ? result.bays * pitch : width - omitLeft * pitch;
        return result;
    }
};
// Fixed per-cell capacity bounds the work of a pathological overlap. A
// saturated cell keeps the base architecture and omits its projections.
struct Bucket {
    std::array<uint16_t, 160> ids;
    size_t count{};
    bool full() const { return count == ids.size(); }
    void insert(uint32_t index) {
        if (!full())
            ids[count++] = uint16_t(index);
    }
    auto entries() const { return std::span(ids).first(count); }
};
static_assert(lotLimit <= 65535 && roadLimit <= 65535);
struct Cell {
    Bucket lots, roads;
};
int cell(float p) {
    return std::clamp(int((p + extentM) / pitch), 0, cells - 1);
}
bool nearSquare(Point lo, Point hi, float r) {
    return lo.x < r && lo.z < r && hi.x > -r && hi.z > -r;
}
struct Chart {
    Point origin;
    float scale;
    Point operator()(Point p) const { return {origin.x + p.x * scale, origin.z + p.z}; }
};
struct Page {
    TileKey key{};
    uintptr_t id{};
    uint32_t count{};
    float x{}, z{}, scale{};
    bool operator==(const Page&) const = default;
};
using Pages = std::array<Page, citySlots>;

// The picker owns full volumes, roof triangles and IDs. The immutable
// facade index only needs wall rings, the original order and their bounds.
struct BayFootprint {
    Point center;
    float top, base, floor, halfX, halfZ;
    uint32_t first, count, seed, paint;
    Building expand() const {
        return {{center.x, top, center.z, 0},
                {1, 0, halfX, halfZ},
                first,
                count,
                0,
                0,
                seed,
                paint,
                base,
                floor,
                {}};
    }
};

struct BayData {
    std::vector<BayFootprint> footprints;
    std::vector<Point> points;
    std::vector<Group> groups;
    bay::RoadMap streets;
    void assign(const District& d) {
        footprints.clear();
        groups.clear();
        points.clear();
        auto r = d.table.region[1];
        if (r.first > d.groups.size() || r.buildings > d.groups.size() - r.first)
            return;
        groups.assign(d.groups.begin() + r.first, d.groups.begin() + r.first + r.buildings);
        footprints.reserve(d.buildings.size());
        for (const auto& b : d.buildings)
            footprints.push_back({{b.center.x, b.center.z},
                                  b.center.y,
                                  b.base,
                                  b.floor,
                                  b.axes.z,
                                  b.axes.w,
                                  b.first,
                                  b.count,
                                  b.seed,
                                  b.paint});
        points = d.points;
    }
};

float bayGround(Terrain terrain, Point p) {
    return float(.1 * elevation(terrain.bay, p.x, p.z, bayExtent));
}

// Buildings on opposite sides of a page seam share the same small grid.
// Its coordinates are relative to the eye when the neighbourhood was built.
// Only owned, copied numbers survive a tile eviction.
struct Neighbourhood {
    std::array<Cell, cells * cells> grid;
    std::array<Chart, citySlots> charts{};
    std::vector<Lot> lots;
    std::vector<Road> roads;
    std::vector<Panel> panels;
    std::vector<Point> outline;
    Pages pages{};
    Point anchor{};
    float parallel{};
    bool full{}, baked{};
    BayData district;

    void index(Point lo, Point hi, float pad, uint32_t i, bool road) {
        for (int z = cell(lo.z - pad); z <= cell(hi.z + pad); ++z)
            for (int x = cell(lo.x - pad); x <= cell(hi.x + pad); ++x) {
                auto& bucket = grid[z * cells + x];
                auto& list = road ? bucket.roads : bucket.lots;
                list.insert(i);
            }
    }
    void addRoads(const VectorTile& tile, Chart chart) {
        float factor = float(tile.span) / (vectorGroundSide * 64.f);
        // Match TileBuilder::local's curvature correction near the seam.
        float bend = float(.5 * (360. * rad / (1 << cityZoom)) * std::sin(tile.origin.lat * rad) / tile.span);
        auto unpack = [&](uint32_t p) {
            float x = (float(p & 65535u) - 24576.f) * factor, z = (float(p >> 16) - 24576.f) * factor;
            return chart({x, z * (1 + z * bend)});
        };
        for (auto l : tile.streets) {
            auto a = unpack(l.a), b = unpack(l.b);
            auto lo = min2(a, b), hi = max2(a, b);
            if (!nearSquare(lo, hi, extentM + 22))
                continue;
            if (roads.size() >= roadLimit) {
                full = true;
                return;
            }
            float half = float(l.traits & 4095u) * .005f;
            bool shop = half >= 1.28f && !(l.traits & (7u << 13));
            index(lo, hi, 36 + half, uint32_t(roads.size()), true);
            roads.push_back({a, b, half, shop});
        }
    }
    void addLot(const VectorTile* tile, Chart chart, uint32_t parent, const Building& b) {
        auto points = std::span(tile ? tile->points : district.points);
        if (b.count < 3 || b.first > points.size() || b.count > points.size() - b.first)
            return;
        Point center = chart({b.center.x, b.center.z});
        float pad = extentM + std::abs(b.axes.z) + std::abs(b.axes.w);
        if (std::abs(center.x) > pad || std::abs(center.z) > pad)
            return;
        if (lots.size() >= lotLimit || outline.size() + b.count > pointLimit) {
            full = true;
            return;
        }
        auto loop = points.subspan(b.first, b.count);
        uint32_t first = uint32_t(outline.size());
        Point lo = chart(loop[0]), hi = lo;
        for (auto p : loop) {
            auto q = chart(p);
            outline.push_back(q);
            lo = min2(lo, q);
            hi = max2(hi, q);
        }
        uint32_t owner = uint32_t(lots.size());
        auto area = tile ? character(tileLocation(*tile, {b.center.x, b.center.z}), b)
                         : Character{California, false, false,
                                     (b.paint & 0x01000000u) && b.center.y - b.floor < 17.f};
        lots.push_back({parent, first, b.count, lo, hi, area, b});
        index(lo, hi, 15, owner, false);
        if (b.base > b.floor || b.center.y - b.floor < 2.6f || !nearSquare(lo, hi, reach + refresh + 3))
            return;
        Layout pattern(b);
        if (pattern.eaves < 2.6f)
            return;
        float seam = tile ? float(.5 * tile->span) : 0.f;
        for (uint32_t e = 0; e < b.count; ++e) {
            if (tile && (b.paint & architecture::joinedWall) &&
                architecture::neighbours(loop.data(), b.count, e, true).next != (e + 1) % b.count)
                continue;
            Point a = loop[e], c = loop[(e + 1) % b.count], delta = c - a;
            float len = std::sqrt(squared(delta));
            if (len < pattern.bay * .90f)
                continue;
            // A cut across a tile is an internal wall, not a frontage.
            if (tile && ((std::abs(delta.x) < .01f && std::abs(std::abs(a.x) - seam) < .03f) ||
                         (std::abs(delta.z) < .01f && std::abs(std::abs(a.z) - seam) < .17f)))
                continue;
            auto t = delta * (1.f / len);
            // An acute parcel corner can be thinner than a standard fixing.
            // At 4 cm from the joint, stay inside both adjoining walls.
            auto fixing = [&](Point v, float sign) {
                float across = sign * dot(t, v), into = -dot(normal(t), v);
                return across > 0.f && into > 0.f ? std::clamp(.04f * into / across, .001f, embed) : embed;
            };
            float inset = std::min(fixing(loop[(e + b.count - 1) % b.count] - a, 1.f),
                                   fixing(loop[(e + 2) % b.count] - c, -1.f));
            int count = std::max(1, int(std::floor(len / pattern.bay + .095f)));
            // Split long walls on a mullion so occlusion, LOD and shop
            // ownership can change along a block without resetting the UVs.
            int groups = std::max(1, (count + 5) / 6);
            for (int j = 0; j < groups; ++j) {
                int from = count * j / groups, end = count * (j + 1) / groups;
                float x = from * pattern.bay;
                float w = (j + 1 == groups ? len : end * pattern.bay) - x;
                Point start = a + t * x;
                if (squared(chart(start + t * (.5f * w))) > square(reach + refresh + 14))
                    continue;
                if (panels.size() >= panelLimit) {
                    full = true;
                    return;
                }
                uint32_t seed = recipe((uint64_t(b.seed) << 32) | (e << 12) | uint32_t(j));
                uint8_t word = uint8_t(((b.seed >> 8) + e * 3 + j * 7) & 15u);
                panels.push_back(
                    {start, t, w, owner, seed, end - from, j == 0, j + 1 == groups, word, inset});
            }
        }
    }
    void reset(const Frame& f) {
        baked = f.site.w == 1;
        anchor = {f.site.x, f.site.y};
        parallel = f.site.z;
        pages = {};
        lots.clear();
        roads.clear();
        panels.clear();
        outline.clear();
        full = false;
        for (auto& c : grid)
            c.lots.count = c.roads.count = 0;
    }
    void buildBay(const Frame& f) {
        reset(f);
        charts[0] = {{-anchor.x, -anchor.z}, 1};
        for (const auto& g : district.groups) {
            if (full)
                break;
            if (std::abs(g.sphere.x - anchor.x) > g.sphere.w + extentM ||
                std::abs(g.sphere.z - anchor.z) > g.sphere.w + extentM ||
                g.first > district.footprints.size() || g.count > district.footprints.size() - g.first)
                continue;
            for (uint32_t i = g.first; i < g.first + g.count && !full; ++i)
                addLot(nullptr, charts[0], i, district.footprints[i].expand());
        }
    }
    void build(std::span<const CityEntry> entries, const CityMap& map, const Frame& f, const Pages& wanted) {
        reset(f);
        pages = wanted;
        for (uint32_t i = 0; i < citySlots && !full; ++i)
            if (pages[i].id) {
                auto tr = map.transform[i];
                charts[i] = {{tr.x - anchor.x, tr.y - anchor.z}, tr.z};
                auto& tile = *entries[i].tile;
                addRoads(tile, charts[i]);
                for (uint32_t j = 0; j < pages[i].count && !full; ++j)
                    addLot(&tile, charts[i], i * maxVectorBuildings + j, tile.buildings[j]);
            }
    }

    // Clip a neighbour's boundary to the length of this panel. The near
    // depth of the surviving interval bounds every projection on the panel.
    static float clearance(Point a, Point b, float width, float minimum) {
        if (a.x > b.x)
            std::swap(a, b);
        if (a.x > width || b.x < -width)
            return 100;
        float dz = (b.z - a.z) / std::max(.00001f, b.x - a.x);
        if (a.x < -width)
            a.z += (-width - a.x) * dz;
        if (b.x > width)
            b.z -= (b.x - width) * dz;
        if (std::max(a.z, b.z) < minimum)
            return 100;
        return std::max(minimum, std::min(a.z, b.z));
    }
    // The baked surface is a raster, including streets running along a
    // hill and intersections cutting across one end of a frontage. Sample
    // its full width for clearance, then find a curb in front of the wall.
    void surveyBay(Panel& p, float gap, float barrier, Terrain terrain) const {
        Point t = p.tangent, n = normal(t);
        Point middle = p.start + t * (.5f * p.width);
        auto& streets = district.streets;
        float room = std::min(4.75f, .46f * gap - .035f);
        int probes = std::max(2, int(std::ceil(p.width / 1.4f)));
        for (int i = 0; i <= probes; ++i) {
            float x = .09f + (p.width - .18f) * float(i) / probes;
            room = std::min(room, streets(p.start + t * x).curb - .38f);
        }
        if (room < .16f)
            return;
        // The signed field is bilinearly reconstructed from 3 m samples.
        // Probe the proposed far edge as well. Near crossings it can be
        // closer than the distance read at the wall would suggest.
        for (int retry = 0; retry < 3; ++retry) {
            float curb = 12.8f;
            for (int i = 0; i <= probes * 2; ++i)
                curb = std::min(curb,
                                streets(p.start + t * (p.width * float(i) / (2 * probes)) + n * room).curb);
            if (curb >= .52f)
                break;
            room -= std::max(.24f, 1.28f * (.55f - curb));
            if (room < .16f || retry == 2)
                return;
        }
        float limit = std::min(barrier, 16.5f);
        for (float outward = 1.5f; outward < limit; outward += 1.5f) {
            Point q = middle + n * outward;
            auto mark = streets(q);
            if (mark.curb > .6f || mark.half < 3.25f)
                continue;
            // A nearby return wall can see the same road edge-on. Check
            // the edge gradient and require the road to continue across
            // the face, leaving narrow service drives unadorned.
            float span = std::min(3.2f, p.width * .42f);
            auto a = streets(q + t * span), b = streets(q - t * span);
            if (std::abs(a.curb - b.curb) > span * 1.18f || std::max(a.curb, b.curb) > .72f * span)
                continue;
            const auto& parent = lots[p.lot].building;
            p.street = true;
            p.retail = bool(parent.paint & 0x80000000u) || bay::shops(q, t);
            p.terrace = bay::steiner(middle, t, p.width);
            p.ground = bayGround(terrain, middle + n * .25f);
            p.depth = room;
            return;
        }
    }
    // An irregular corner lot can have several street-facing edges. Fit
    // the principal stairs once on the short frontage, not on every jog.
    // Decide from the whole parcel, independently of the view direction.
    void surveyLot(uint32_t panel, Terrain terrain) {
        auto owner = panels[panel].lot;
        auto& b = lots[owner].building;
        uint32_t first = panel;
        while (first && panels[first - 1].lot == owner)
            --first;
        uint32_t best = noPanel;
        float score = -1e6f;
        for (uint32_t i = first; i < panels.size() && panels[i].lot == owner; ++i) {
            auto& p = panels[i];
            survey(p, terrain);
            if (!p.street)
                continue;
            p.secondary = !p.retail;
            float rank = (p.retail ? 100.f : 0.f) + (p.width >= 4.13f ? 10.f : 0.f) -
                         .8f * std::abs(p.width - 2.f * std::min(b.axes.z, b.axes.w)) + .28f * p.depth;
            if (rank > score) {
                best = i;
                score = rank;
            }
        }
        if (best != noPanel)
            panels[best].secondary = false;
    }
    void survey(Panel& p, Terrain terrain) const {
        const auto& owner = lots[p.lot];
        const auto& chart = charts[baked ? 0 : owner.parent / maxVectorBuildings];
        Point mid = chart(p.start + p.tangent * (.5f * p.width));
        Point t{p.tangent.x * chart.scale, p.tangent.z};
        t = t * (1.f / std::sqrt(squared(t)));
        Point n = normal(t);
        auto local = [&](Point q) {
            auto d = q - mid;
            return Point{dot(d, t), dot(d, n)};
        };
        auto& bucket = grid[cell(mid.z) * cells + cell(mid.x)];
        p.depth = 0;
        if (bucket.roads.full() || bucket.lots.full())
            return;
        // Cornices over an internal shop division run right up to the next
        // panel. Only the two outer corners have the setback at both ends.
        float half = .5f * p.width - (p.left && p.right ? .041f : 0.f);
        float gap = 100, barrier = 100;
        for (auto index : bucket.lots.entries()) {
            auto& l = lots[index];
            // Ray crossings also catch an edge wholly inside a neighbour,
            // including the paired, hidden cuts used to bridge a courtyard.
            if (!nearSquare(l.lo - mid, l.hi - mid, half + 14))
                continue;
            // Some podiums and towers have co-located, same-facing
            // street walls. Give the taller ground-based part the frontage.
            auto height = [](const Building& b) { return b.base > b.floor ? 0.f : b.center.y; };
            const auto& aBuilding = l.building;
            const auto& bBuilding = owner.building;
            bool prior = height(aBuilding) > height(bBuilding) ||
                         (height(aBuilding) == height(bBuilding) &&
                          (aBuilding.seed > bBuilding.seed ||
                           (aBuilding.seed == bBuilding.seed && l.parent < owner.parent)));
            bool inside = false;
            auto ring = std::span(outline).subspan(l.first, l.count);
            Point a = local(ring.back());
            for (auto q : ring) {
                Point b = local(q);
                if (prior && a.x < b.x && std::abs(a.z) < .041f && std::abs(b.z) < .041f &&
                    std::min(half, b.x) - std::max(-half, a.x) > .25f)
                    return;
                if ((a.x < 0) != (b.x < 0)) {
                    float hit = a.z - a.x * (b.z - a.z) / (b.x - a.x);
                    if (hit > .035f) {
                        inside = !inside;
                        barrier = std::min(barrier, hit);
                    }
                }
                gap = std::min(gap, clearance(a, b, half, .035f));
                a = b;
            }
            if (inside || gap < .33f)
                return;
        }
        if (baked) {
            surveyBay(p, gap, barrier, terrain);
            return;
        }
        // Each side gets less than half of a narrow alley. Keep a kerb
        // allowance even when a street crosses a corner obliquely.
        float room = std::min(2.35f, .46f * gap - .035f);
        bool walkClear = true;
        for (auto index : bucket.roads.entries()) {
            auto& road = roads[index];
            Point a = local(road.a), b = local(road.b);
            float margin = road.half + .33f;
            float curb = clearance(a, b, .5f * p.width + margin, -margin) - margin;
            room = std::min(room, curb);
            // Pedestrians follow explicit paths or walk 2.25 m from
            // the kerb, sometimes two abreast. Leave both tracks free.
            if (curb < (road.retail ? 4.32f : 1.89f))
                walkClear = false;
            if (room < .14f)
                return;
            if (!road.retail)
                continue;
            auto v = b - a;
            auto nearest = a + v * std::clamp(-dot(a, v) / std::max(.00001f, squared(v)), 0.f, 1.f);
            if (nearest.z > road.half && nearest.z - road.half < std::min(barrier, 22.f) &&
                std::abs(nearest.x) < nearest.z * .98f && std::abs(v.x) > .36f * std::abs(v.z))
                p.street = true;
        }
        p.depth = room;
        p.dining = p.street && walkClear && room > 1.34f;
    }

    // A single acute corner or an oblique kerb used to suppress the
    // whole frontage. Retry up to three shorter runs through the same
    // clearance checks. Cache only the longest safe run on this panel.
    void surveyRun(Panel& p, Terrain terrain) const {
        survey(p, terrain);
        if (baked || p.depth > 0 || p.bays < 3)
            return;
        float pitch = Layout(lots[p.lot].building).bay;
        for (uint8_t cut : {1, 2, 3}) {
            Panel trial = p;
            trial.omitLeft = cut & 1;
            trial.omitRight = cut >> 1;
            trial.street = false;
            trial = trial.fitted(pitch);
            survey(trial, terrain);
            if (trial.depth > p.depth) {
                p.omitLeft = trial.omitLeft;
                p.omitRight = trial.omitRight;
                p.depth = trial.depth;
                p.street = trial.street;
                p.dining = trial.dining;
            }
            if (cut == 2 && p.depth > 0)
                return;
        }
    }
};

// Widths and depths here are full dimensions, in metres. A positive offset
// is on the street side. Mounted pieces bite into the wall by a few cm.
struct Parts {
    std::vector<FacadePart>& out;
    Point start, t;
    uint32_t parent, seed;
    float inset = embed;
    bool overflow{};

    void box(float x, float y, float d, float w, float h, float depth, uint32_t color, Material kind,
             uint32_t key = 0, bool across = false) {
        if (out.size() >= maxFacadeDetails) {
            overflow = true;
            return;
        }
        Point p = start + t * x + normal(t) * d;
        Point axis = across ? normal(t) : t;
        out.push_back({{p.x, y, p.z, h * .5f},
                       {axis.x, axis.z, w * .5f, depth * .5f},
                       kind == ShopGlass ? color : color & 0xffffffu,
                       (key || kind == Sign || kind == ShopGlass || kind == Entrance) ? key : seed,
                       kind,
                       parent});
    }
    void fixed(float x, float y, float w, float h, float projection, uint32_t color, Material kind,
               uint32_t key = 0) {
        box(x, y, .5f * (projection - inset), w, h, projection + inset, color, kind, key);
    }
};

struct Front {
    Parts& m;
    const Panel& p;
    const Building& b;
    Character area;
    Layout grid;
    float horizontal2, eye, scale; // eye relative to this building's floor datum
    uint32_t trim, frame;

    bool close(float y, float limit) const {
        return horizontal2 + square(y - eye) < square(std::min(reach, scale * limit));
    }
    void mount(float x, float y, float w, float h, float d, uint32_t c, Material k = Stone,
               uint32_t key = 0) {
        m.fixed(x, b.floor + y, w, h, std::min(p.depth, d), c, k, key);
    }
    // The low four bits choose lettering in facade.frag. A coprime
    // stride keeps consecutive names distinct on a shared sign frame.
    uint32_t signSeed(uint32_t index) const {
        auto variety = recipe((uint64_t(p.seed) << 32) | index);
        // Sign and shop glass share a tenant, language and display scheme.
        return (variety & 0x00fffff0u) | (uint32_t(area.style) << 24) | ((p.word + index * 5u) & 15u);
    }
    bool castIron() const {
        return area.style == NewYork && !area.lights && !grid.glass && grid.floors >= 3 && grid.floors <= 9 &&
               architecture::SurveyWall::unpack(uint32_t(b.equipment.w)).height < 36.f;
    }
    int doorBay() const { return int((p.seed >> 16) % uint32_t(p.bays)); }
    using enum ShopWindow::Display;
    // Each row follows the sign choices in shop_signs.hpp. A shop has one
    // main display and a selection of related pieces in shop_rooms.glsl.
    // The entire tenant, including the entrance, must share the room key.
    ShopWindow::Display trade() const {
        constexpr ShopWindow::Display shops[][16]{
            {Espresso, Dress, Reception, Bakery, Tables, Books, Chair, Produce, Booth, Bar, Espresso, Library,
             Flowers, Lounge, Bags, Scents},
            {Dress, Bags, Tables, Clothing, Tables, Books, Reception, Bakery, Wine, Boutique, Flowers,
             Produce, Scents, Clothing, Chair, Bags},
            {Clothing, Flowers, Bakery, Dress, Vases, Produce, Reception, Bags, Tables, Bar, Books, Clothing,
             Booth, Espresso, Boutique, Bags},
            {Tables, Console, Reception, Palms, Lounge, Espresso, Ramen, Chair, Ramen, Bar, Scents, Scents,
             Library, Lounge, Chair, Reception},
            {Flowers, Books, Bar, Espresso, Wine, Cakes, Vases, Bakery, Bakery, Clothing, Console, Dress,
             Tables, Chair, Bakery, Reception},
            {Lounge, Espresso, Reception, Produce, Produce, Bakery, Bakery, Flowers},
            {Espresso, Books, Wine, Bakery, Library, Bar, Scents, Booth, Produce, Tables, Nursery, Console,
             Tables, Produce, Ramen, Bakery}};
        unsigned row = area.style == California ? 6
                       : area.style == Alpine   ? 5
                       : area.style == Italy    ? 4
                       : area.style == Japan    ? 3
                       : area.style == Britain  ? 2
                       : area.style == Paris    ? 1
                                                : 0;
        return grid.glass && !area.lights && p.seed % 4 != 0
                   ? ((p.seed & 16u) ? Reception : Chair)
                   : shops[row][p.word % (area.style == Alpine ? 8 : 16)];
    }
    bool diningRoom() const {
        if (grid.home || grid.glass || p.bays < 2 || grid.bay < 2.14f ||
            (area.style != Paris && area.style != Italy))
            return false;
        auto service = trade();
        return service == Bakery || service == Tables || service == Bar || service == Espresso ||
               service == Cakes || service == Booth;
    }
    uint32_t shopSeed(int bay, bool shade) const {
        auto step = uint32_t(std::round(grid.bay * 64));
        auto room = uint32_t(std::clamp(std::round((grid.rise - 2.f) * 8), 0.f, 31.f));
        return step | (trade() << 8) | (uint32_t(doorBay()) << 13) | (uint32_t(shade) << 29) |
               uint32_t(bay << 16) | uint32_t(p.bays << 19) | (p.seed & (3u << 22)) | (room << 24);
    }
    // Deep jambs and a sill bring the shopfront forward. The door stays
    // on the parent wall so there is no cut through the building volume.
    void entranceTrim(float x, float w, float h, float projection, bool retail, bool period, uint32_t paint) {
        float spread = std::min({.5f * (grid.bay - w), p.width - x - .5f * w, .196f});
        float jamb = std::max(.043f, spread - .051f);
        uint32_t metal = period ? 0xa28451 : 0xb3b3a9;
        for (float s : {-1.f, 1.f}) {
            float post = x + s * (.5f * w + .5f * jamb);
            mount(post, h * .5f, jamb + .022f, h + .12f, .138f + projection, retail ? paint : trim,
                  period ? Moulding : Metal);
            if (projection > 0.f && close(1.4f, 49))
                mount(post, .189f, jamb + .073f, .495f, .176f + projection, period ? trim : frame, Moulding);
        }
        mount(x, h + .048f, w + 2 * jamb, .119f, .155f + projection, retail ? paint : trim,
              retail && projection > 0.f ? Soffit : Metal);
        if (!close(1.3f, 51))
            return;
        // A pull bar is connected only at the ends, leaving daylight
        // behind it. On a pair of leaves the pulls face one another.
        bool pair = retail && w > 1.45f;
        if (pair)
            mount(x, h * .5f, .066f, h, .093f, paint, Metal);
        for (int i = 0; i <= int(pair); ++i) {
            float u = x + (pair ? (i ? -.112f : .112f) : w * .341f);
            m.box(u, b.floor + 1.078f, .124f, .029f, retail ? .595f : .202f, .028f, metal, Metal);
            for (float sign : {-1.f, 1.f})
                m.box(u, b.floor + 1.078f + sign * (retail ? .244f : .074f), .094f, .032f, .031f, .077f,
                      metal, Metal);
        }
        mount(x, .051f, w, .092f, .155f + projection, frame, Metal);
        if (retail) {
            mount(x, .169f, w - .029f, .159f, .082f, period ? metal : paint, Metal);
            if (projection > 0.f) {
                mount(x, .016f, w + .149f, .056f, .257f + projection, period ? trim : frame);
                mount(x, .102f, w - .036f, .017f, .144f + projection, metal, Metal);
            }
        } else {
            mount(x, h + .153f, w + .34f, .128f, .247f, trim, Moulding);
            mount(x, .88f, .27f, .058f, .087f, 0xb28e54, Metal);
        }
    }
    // A cap fan and two half cylinders reuse the existing twelve
    // triangles per part, including the silhouette in the shadow map.
    void round(float x, float y, float d, float radius, float height, uint32_t face, uint32_t rim) {
        for (uint32_t part : {1u, 2u})
            m.box(x, y - height * .5f, d, radius * 2, height, radius * 2, rim, CafeFurniture, part);
        m.box(x, y, d, radius * 2, .004f, radius * 2, face, CafeFurniture, 3);
    }
    void cafeEntrance() {
        if (!diningRoom() || p.depth < .61f || grid.rise < 2.99f || !close(1.7f, 48))
            return;
        // The menu belongs to the nearest pier, leaving the door and
        // pavement clear. An opal lamp hangs above the brass frame.
        float x = (doorBay() < p.bays / 2 ? doorBay() + 1 : doorBay()) * grid.bay;
        constexpr uint32_t brass = 0x8b6f42;
        m.box(x, b.floor + 1.479f, .397f, .498f, .784f, .068f, brass, Menu, signSeed(0));
        for (float y : {1.086f, 1.878f})
            mount(x, y, .535f, .045f, .449f, 0x503a2e, Moulding);
        mount(x, 2.278f, .117f, .059f, .541f, iron, Metal);
        for (uint32_t side : {1u, 2u}) {
            m.box(x, b.floor + 2.119f, .503f, .169f, .274f, .169f, 0xe1c393, Sconce, side);
            for (float y : {1.984f, 2.259f})
                m.box(x, b.floor + y, .503f, .186f, .054f, .186f, brass, Sconce, side + 2u);
        }
        m.box(x, b.floor + 1.947f, .503f, .056f, .034f, .056f, brass, Metal);
    }
    void cafe(float x, float floor, int bay) {
        constexpr uint32_t cane = 0xb88650, brass = 0xb89860;
        uint32_t cloth = (p.seed & 0x100u) ? 0x8b2830 : 0x2b4b43;
        round(x, floor + .753f, .813f, .306f, .049f, 0xe1d7be, brass);
        m.box(x, floor + .38f, .813f, .079f, .712f, .079f, iron, Metal);
        round(x, floor + .069f, .813f, .183f, .121f, iron, iron);
        if (close(.9f, 28.f)) {
            // A china cup and saucer in front of a folded menu.
            float q = x + (bay % 2 ? .102f : -.103f);
            round(q, floor + .768f, .896f, .078f, .016f, 0xddd4bf, pale);
            round(q, floor + .85f, .896f, .045f, .083f, 0x3e2717, pale);
            float side = bay % 2 ? 1.f : -1.f;
            for (float y : {.791f, .834f})
                m.box(q + .056f * side, floor + y, .896f, .038f, .012f, .012f, pale, Metal);
            m.box(q + .072f * side, floor + .813f, .896f, .012f, .051f, .012f, pale, Metal);
            m.box(x, floor + .84f, .668f, .127f, .175f, .023f, cloth, Menu, signSeed(0));
        }
        for (float sign : {-1.f, 1.f}) {
            float seat = x + sign * .555f;
            float back = .527f + .028f * sign;
            for (float u : {-.137f, .137f})
                for (float d : {-.135f, .135f})
                    m.box(seat + u, floor + .183f, back + d, .036f, .494f, .036f, cane, Metal);
            for (float offset : {-.135f, .135f}) {
                m.box(seat, floor + .162f, back + offset, .294f, .025f, .025f, cane, Metal);
                m.box(seat + offset, floor + .174f, back, .026f, .025f, .29f, cane, Metal);
            }
            round(seat, floor + .458f, back, .218f, .041f, cloth, cane);
            m.box(seat, floor + .687f, back, .421f, .49f, .356f, cloth, CafeFurniture, 4);
        }
    }

    bool clapboard() const {
        return area.style == NorthAmerica && grid.home && architecture::wallOf(b) == architecture::Siding;
    }
    bool hasPorch() const {
        return clapboard() && p.dining && p.left && p.right && p.bays >= 2 && p.bays <= 5 &&
               p.width < 14.5f && grid.floors <= 3 && grid.rise >= 2.69f && b.seed % 5 != 0;
    }
    // A timber porch occupies the same one or two bays on each storey.
    // Use the independently surveyed pavement at the feet of the outer
    // posts. Never cantilever the structure over a tight pedestrian path.
    void porch(float sill, auto grade) {
        if (!hasPorch() || !close(grid.eaves * .5f, 115))
            return;
        const int bay = doorBay(), span = p.bays > 2 && (b.seed & 16u) ? 1 : 2;
        const int first = std::min(bay, p.bays - span);
        const float left = .159f + first * grid.bay,
                    right = std::min(p.width, (first + span) * grid.bay) - .159f;
        const float x = .5f * (left + right), width = right - left, depth = std::min(1.81f, p.depth - .066f);
        const float edge = depth - .133f;
        const float door = (bay + .5f) * grid.bay;
        if (width < 2.f || std::min(door - left, right - door) < .86f)
            return;
        float footL = grade(left + .097f, edge), footR = grade(right - .097f, edge);
        if (std::max(std::abs(footL - sill), std::abs(footR - sill)) > .39f)
            return;
        const int levels = (grid.floors == 3 || (b.seed & 4u)) ? grid.floors : 1;
        const float roof = b.floor + levels * grid.rise - .17f;
        if (roof - sill < 2.57f)
            return;
        constexpr uint32_t rail = 0xd7d3c5;
        const uint32_t post = b.seed & 2u ? rail : 0xc0b7a4;
        const uint32_t edgePaint = b.seed & 1u ? 0x6e6e63 : 0x495c5d;
        m.fixed(x, sill - .186f, width, .394f, depth, 0x77716a, Stone);
        m.fixed(x, sill + .023f, width + .073f, .064f, depth + .035f, edgePaint, Timber);
        m.fixed(x, roof, width + .158f, .138f, depth + .061f, edgePaint, Timber);
        m.fixed(x, roof - .123f, width + .049f, .142f, depth, post, Moulding);
        float posts[3]{left + .109f, first * grid.bay + grid.bay, right - .109f};
        if (span == 1)
            posts[1] = posts[2];
        for (int i = 0; i <= span; ++i) {
            float a = posts[i];
            float y = std::lerp(footL, footR, (a - left) / width) - .049f;
            m.box(a, .5f * (roof + y), edge, .151f, roof - y, .166f, post, Timber);
            if (close(roof - b.floor, 62))
                m.box(a, roof - .25f, edge, .241f, .136f, .216f, rail, Moulding);
        }
        for (int k = 0; k < levels; ++k) {
            float base = k ? b.floor + k * grid.rise : sill + .046f;
            if (k)
                m.fixed(x, base - .109f, width, .22f, depth, post, Timber);
            for (float a : {posts[0], posts[span]}) {
                m.fixed(a, base + .927f, .087f, .083f, edge, rail, Timber);
                m.fixed(a, base + .119f, .057f, .077f, edge, edgePaint, Timber);
                if (close(base - b.floor, 55))
                    for (float d = .224f; d < edge - .13f; d += .186f)
                        m.box(a, base + .52f, d, .041f, .817f, .041f, rail, Timber);
            }
            for (int j = 0; j < span; ++j) {
                if (!k && j + first == bay)
                    continue;
                float mid = .5f * (posts[j] + posts[j + 1]), w = posts[j + 1] - posts[j];
                m.box(mid, base + .927f, edge, w, .084f, .088f, rail, Timber);
                m.box(mid, base + .119f, edge, w, .085f, .082f, edgePaint, Timber);
                if (close(base - b.floor, 69)) {
                    int n = int(std::ceil(w / .156f));
                    for (int r = 1; r < n; ++r)
                        m.box(posts[j] + w * r / n, base + .52f, edge, .045f, .82f, .044f, rail, Timber);
                }
            }
        }
    }

    // The streamed building has one surveyed base at its centre. Fit the
    // threshold to the local pavement while keeping the first cornice at
    // precisely the same height. Each display shares the entrance datum.
    void onPavement(const VectorTile& tile, Terrain terrain) {
        if (!p.street || grid.factory || !close(2, 181))
            return;
        const float datum = float(terrain.surface(tileLocation(tile, {b.center.x, b.center.z})));
        auto grade = [&](float x, float out) {
            auto at = p.start + p.tangent * x + normal(p.tangent) * out;
            return float(terrain.surface(tileLocation(tile, at))) - datum;
        };
        float doorstep = grade((doorBay() + .5f) * grid.bay, .24f);
        float lift = std::clamp(doorstep - b.floor, -.97f, std::clamp(grid.rise - 2.57f, 0.f, .79f));
        auto plinth = b;
        plinth.floor += lift;
        Front adjusted{m, p, plinth, area, grid, horizontal2, eye - lift, scale, trim, frame};
        adjusted.grid.rise -= lift;
        adjusted.shops();
        porch(plinth.floor, grade);

        if (!p.dining || !diningRoom() || !close(1.f, 52))
            return;
        for (int i = 0; i < p.bays; ++i) {
            if (i == doorBay() || (p.bays >= 4 && (i + int(p.seed & 1u)) % 2))
                continue;
            float x = (i + .5f) * grid.bay;
            float foot = grade(x, .66f);
            // Chair legs clear a shallow crossfall. A steeper walk keeps
            // the window display only.
            if (std::abs(grade(x - .79f, .34f) - foot) > .043f ||
                std::abs(grade(x + .79f, .34f) - foot) > .043f || std::abs(grade(x, 1.11f) - foot) > .043f)
                continue;
            cafe(x, foot, i);
        }
    }

    void izakaya(float door, float width, float top) {
        if (area.style != Japan || grid.glass || p.depth < .88f || !close(2.4f, 54) ||
            (p.word != 6 && p.word != 8) || top < 2.39f)
            return;
        // Noren hung inside the lintel. Each cloth carries one character
        // of the restaurant's four-kana name. Leave a clear head height.
        const float y0 = top - .19f;
        const float h = std::min(.512f, y0 - 2.02f), panel = (width + .092f) * .25f;
        const uint32_t fabric = (p.seed & 0x100u) ? 0x342e36 : 0x24364d;
        m.box(door, b.floor + y0, .342f, width + .16f, .041f, .056f, 0x724e37, Timber);
        for (float offset : {-1.f, 1.f})
            mount(door + offset * (.5f * width + .038f), y0, .032f, .044f, .369f, iron, Metal);
        for (unsigned i = 0; i < 4; ++i)
            m.box(door + (float(i) - 1.5f) * panel, b.floor + y0 - h * .5f, .341f, panel - .024f, h, .026f,
                  fabric, Noren, (uint32_t(p.word) << 8u) | i);
        if (!close(2.4f, 43))
            return;
        // A bracketed rail and ribbed paper shades mounted over the door.
        // Projection stays inside the measured frontage clearance.
        float middle = std::clamp(door, 1.72f, p.width - 1.72f);
        float w = std::min(5.47f, 2.f * std::min(middle - .154f, p.width - middle - .154f));
        float rail = top + .138f;
        constexpr float depth = .632f;
        m.box(middle, b.floor + rail, depth, w, .042f, .042f, iron, Metal);
        for (float x : {middle - .46f * w, middle + .46f * w})
            mount(x, rail, .048f, .049f, .67f, iron, Metal);
        int count = std::clamp(int(w / .462f), 4, 11);
        bool red = p.word == 6;
        for (int i = 0; i < count; ++i) {
            float x = middle + ((i + .5f) / count - .5f) * w;
            float y = b.floor + rail - .197f;
            m.box(x, y + .165f, depth, .021f, .069f, .021f, iron, Metal);
            for (float sign : {-1.f, 1.f})
                m.box(x, y + .148f * sign, depth, .128f, .039f, .128f, iron, Metal);
            for (uint32_t slice = 0; slice < 5; ++slice)
                for (uint32_t side : {1u, 2u}) {
                    uint32_t key = slice * 2u + side;
                    if (i % 3 == 1)
                        key |= uint32_t(p.word) << 8;
                    m.box(x, y + .056f * (float(slice) - 2.f), depth, .249f, .056f, .249f,
                          red ? 0xac3323 : 0xeab36a, Lantern, key);
                }
        }
    }

    uint32_t windowName(int bay, bool fascia, bool tent, bool arches) const {
        if (grid.glass || p.bays < 2 || area.style == Japan || tent)
            return 0;
        // A single gold-leaf name on a main display. The number on
        // the pane refers to the same vocabulary as the outer fascia.
        bool traditional = arches || castIron() || area.style == Paris || area.style == Britain;
        if (fascia && (!traditional || (!arches && (p.seed & 3u) != 0u)))
            return 0;
        int selected = doorBay() < p.bays / 2 ? p.bays - 1 : 0;
        if (bay != selected || bay == doorBay())
            return 0;
        return ((uint32_t(area.style) << 4u) | p.word) << 24u;
    }

    void signLamps(float x, float y, float width, float depth) {
        if (depth + .462f > p.depth || width < 2.08f || !close(y, 49.f))
            return;
        int count = std::max(1, int(width / 2.19f + .5f));
        float d = depth + .298f;
        for (int i = 0; i < count; ++i) {
            float at = x + width * ((float(i) + .5f) / count - .5f);
            mount(at, y + .122f, .035f, .033f, d + .016f, iron, Metal);
            m.box(at, b.floor + y + .069f, d, .035f, .117f, .035f, iron, Metal);
            for (uint32_t side : {1u, 2u})
                m.box(at, b.floor + y, d, .269f, .096f, .269f, 0x233232, EnamelLamp, side);
            m.box(at, b.floor + y - .053f, d, .138f, .03f, .138f, 0xcebc94, Soffit);
        }
    }

    void shops() {
        if (!p.street || grid.factory || !close(2, 181))
            return;
        const float bay = grid.bay, rise = grid.rise;
        const float left = .14f, right = std::min(p.width - .14f, bay * p.bays - .08f);
        float length = right - left, mid = (left + right) * .5f;
        bool retail = !grid.home || area.lights;
        bool classic = grid.period || castIron() || area.style == Italy;
        bool arches = retail && area.style == Britain && grid.period && rise >= 3.1f &&
                      (architecture::wallOf(b) == architecture::Limestone || (b.seed & 3u) != 0u);
        bool tent = retail && !grid.glass && !arches && p.depth > .72f && rise >= 2.91f &&
                    p.seed % 100 < (area.style == Paris        ? 64u
                                    : area.style == Japan      ? 39u
                                    : area.style == California ? 49u
                                                               : 28u);
        bool canopy = !tent && !arches && !hasPorch() && p.depth > .54f && (grid.glass || p.seed % 4 == 1);
        bool fascia = retail && (!grid.glass || p.seed % 4 == 0) && p.seed % 7 != 0;
        // A sign needs a clear sightline above the hood, including from
        // the near pavement. Keep a lower, shallower hood under a name.
        if (fascia && rise < 3.51f)
            canopy = false;
        constexpr uint32_t shades[]{0x315953, 0x773238, 0x394757, 0x454440,
                                    0x486255, 0xc7b295, 0x923e33, 0x344143};
        constexpr uint32_t shop[]{0x424749, 0x635442, 0x393734, 0x783934,
                                  0x305249, 0x3f464f, 0x463c39, 0x383634};
        uint32_t cloth = shades[(p.seed >> 12) % 8], paint = shop[(p.seed >> 15) % 8];
        if (area.style == Paris) {
            constexpr uint32_t canvas[]{0x922133, 0x80232a, 0x283534, 0x384a42, 0xc6b79a, 0x2b3644};
            cloth = canvas[(p.seed >> 12) % 6];
            paint = (p.seed & 0x200u) ? 0x382a27 : 0x243433;
        } else if (area.style == Japan) {
            paint = (p.seed & 0x100u) ? 0x333837 : 0x484d50;
        } else if (castIron()) {
            paint = (p.seed & 0x100u) ? 0x242727 : 0x363936;
        } else if (area.style == California) {
            constexpr uint32_t timber[]{0x225656, 0x385763, 0x653d35, 0x485d48};
            paint = timber[(p.seed >> 12) % 4];
        } else if (area.chalet)
            cloth = (p.seed & 0x100u) ? 0x5b6a54 : 0x855046;
        // Keep the same fixed depth as the ray origin in facade.vert.
        const float forward = retail && p.bays > 1 && p.depth > .49f ? .144f : 0.f;
        int entrance = doorBay();
        float door = (.5f + entrance) * bay;
        float dw = std::min({bay * .72f, retail ? 2.08f : 1.12f, 2 * (p.width - door - .11f)});
        float dh = std::min((retail ? .77f : .80f) * rise, retail ? 2.79f : 2.32f);
        if (canopy && fascia)
            dh = std::min(2.46f, dh);
        if (close(1.4f, 114)) {
            // The opening includes the threshold. A narrow reveal and outer
            // jambs leave the adjacent, view-dependent shop panes intact.
            mount(door, .5f * (dh - .18f), dw, dh + .18f, .068f, paint, Entrance,
                  shopSeed(entrance, tent || canopy) | (retail ? 0u : doorPanel));
            entranceTrim(door, dw, dh, forward, retail, classic, paint);
            if (retail) {
                for (int j = 1; j < p.bays; ++j) {
                    float x = j * bay;
                    if (classic && (arches || castIron() || j == 1 || j % 3 == 0)) {
                        // A heavier pier between adjacent window displays.
                        float w = .116f * bay;
                        mount(x, .456f * rise, w, .97f * rise, forward + .223f, trim, Moulding);
                        mount(x, .19f, w + .104f, .53f, forward + .278f, trim);
                        mount(x, .902f * rise, w + .156f, .16f, forward + .259f, trim, Moulding);
                    } else {
                        mount(x, .44f * rise, grid.glass ? .082f : .122f, .93f * rise, forward + .125f, paint,
                              Metal);
                    }
                }
                for (int j = 0; j < p.bays; ++j) {
                    float x = (j + .5f) * bay;
                    if (x == door)
                        continue;
                    float kick = std::min(.89f * bay, 2 * (p.width - x - .09f));
                    mount(x, .049f * rise, kick, .15f * rise, forward + .112f, paint,
                          classic || area.style == California ? StallRiser : Metal);
                    if (close(1.7f, 84)) {
                        // A new pane covers only the existing street opening. Keep the strip of
                        // wall between shops and share the room across all of a tenant's bays.
                        uint32_t key = shopSeed(j, tent || canopy) | (arches ? arcade : 0u);
                        uint32_t glass = (arches ? trim : paint) | windowName(j, fascia, tent, arches);
                        mount(x, .531f * rise, kick, .803f * rise, forward + .068f, glass, ShopGlass, key);
                        if (close(1.6f, 55)) {
                            for (float side : {-1.f, 1.f}) {
                                float edge = x + side * (.5f * kick - .026f);
                                mount(edge, .498f * rise, .057f, .745f * rise, forward + .119f,
                                      arches ? trim : paint, Metal);
                            }
                        }
                        if (arches)
                            mount(x, .913f * rise, .145f, .252f, forward + .118f, trim);
                    }
                    if (close(1, 68)) {
                        mount(x, .124f * rise, kick + .04f, .055f, forward + .154f, classic ? trim : zinc,
                              Metal);
                        if (!grid.glass && !arches) {
                            mount(x, .695f * rise, kick, .071f, forward + .107f, paint, Metal);
                            if (classic && close(1, 43)) {
                                mount(x, .081f * rise, kick - .12f, .044f, forward + .121f, 0x876944, Metal);
                                mount(x, .716f * rise, kick - .06f, .027f, forward + .12f, 0x927952, Metal);
                            }
                        }
                    }
                }
            }
        }
        cafeEntrance();
        if (retail && p.width > 3.48f)
            izakaya(door, dw, dh);
        if (tent) {
            // Cloth is sheared 0.4 m down for each metre of projection.
            float top = std::min(rise - .045f, 3.72f);
            // Some tenants leave an entrance bay uncovered. The canopy
            // remains centred on whole shop windows, even at a clipped end.
            int leave = p.bays >= 4 ? 1 + int((p.seed >> 7) % 2) : 0;
            float west = left, east = right;
            if (door < mid)
                west += leave * bay;
            else
                east -= leave * bay;
            mid = (west + east) * .5f;
            length = east - west;
            float reachM =
                std::min({p.depth, 1.14f + .88f * fraction(p.seed), (top - 2.41f) / .4f - m.inset});
            float lip = top - .40f * (reachM + m.inset);
            mount(mid, (top + lip) * .5f, length, .069f, reachM, cloth, Cloth);
            if ((area.style == Paris || (p.seed & 32u) != 0u) && close(lip, 74)) {
                for (float x : {west + .04f, east - .04f})
                    mount(x, (top + lip) * .5f, .045f, top - lip, reachM, cloth, AwningSide);
            }
            bool lettered = length > 2.8f && ((p.seed & 8u) || area.style == Paris || castIron());
            m.box(mid, b.floor + lip - .104f, reachM - .029f, length, .253f, .058f, cloth,
                  lettered ? Sign : Stone, signSeed(0));
            if (close(lip, 58)) {
                mount(mid, top - .065f, length, .126f, .373f, paint, Soffit);
                m.box(mid, b.floor + lip - .183f, reachM - .028f, length - .02f, .022f, .05f, 0xe0d3bd,
                      Stone);
                for (float x : {west + .085f, east - .085f}) {
                    mount(x, lip - .04f, .041f, .041f, reachM - .03f, frame, Metal);
                    float run = std::min(.44f, reachM * .45f);
                    m.box(x, b.floor + lip - .04f - run * .5f, .5f * run, run + .03f, .035f, .033f, frame,
                          Stringer, p.seed | ascending, true);
                }
            }
        } else {
            if (canopy) {
                float width = std::min({length, 2.14f * bay, 2 * std::min(door - left, right - door)});
                float d = std::min(p.depth, fascia ? .764f : grid.glass ? 2.09f : 1.04f);
                mount(door, dh + .13f, width, .166f, d, frame, Soffit);
                if (close(dh, 83))
                    m.box(door, b.floor + dh + .053f, d - .075f, width - .04f, .071f, .112f, zinc, Metal);
            }
            if (fascia) {
                float h = std::min(.56f, rise - dh - .22f);
                float y = canopy ? rise - .5f * h - .104f : std::min((rise + dh) * .5f, dh + .53f);
                if (h > .26f) {
                    // Masonry piers continue between short fascias. In an arcade
                    // the entrance carries the name and leaves the arches clear.
                    float span = arches ? dw + .20f : length;
                    float centre = arches ? door : mid;
                    float d = std::min(p.depth, forward + (classic ? .276f : .166f));
                    mount(centre, y, span, h + .085f, d - .038f, classic ? paint : frame, Metal);
                    mount(centre, y, span - .13f, h, d, paint, Sign, signSeed(0));
                    if (!canopy && !arches &&
                        (castIron() || area.style == Britain || area.style == California) &&
                        (p.seed & 0x800u) != 0u)
                        signLamps(centre, y + .5f * h + .073f, span - .13f, d);
                    if (classic && close(y, 62)) {
                        mount(centre, y + .5f * h + .045f, span, .061f, d + .057f, paint, Moulding);
                        mount(centre, y - .5f * h - .019f, span, .046f, d + .027f, paint, Soffit);
                    }
                }
            }
        }
        if (retail && !area.lights && !grid.glass && p.depth > .93f && p.width > 5.4f && grid.floors > 1 &&
            !area.chalet && (arches || (p.seed >> 13) % 5 == 1) && close(rise, 66)) {
            // An enamel hanging sign at a pier faces the pavement. Keep its
            // bottom above pedestrians and its brackets below the first sill.
            float x = door < mid ? right - .19f : left + .19f;
            float z = std::min(p.depth, 1.16f);
            float y = tent ? rise + .30f : std::max(2.83f, rise - .44f);
            mount(x, y + .33f, .042f, .049f, z, iron, Metal);
            for (float along : {.34f, z - .14f})
                m.box(x, b.floor + y + .27f, along, .019f, .126f, .019f, iron, Iron);
            m.box(x, b.floor + y, .5f * z + .09f, z - .18f, .46f, .092f, paint, Sign, signSeed(0), true);
        }
    }

    // Use the entire wall grid for the placement and let each tenant own
    // its colour and artwork. A shared seed made adjacent screens repeat.
    void displayBoard(float x, float bottom, float w, float h, uint32_t index, bool luminous) {
        constexpr uint32_t colors[]{0x96372e, 0x274765, 0xdbcfae, 0x26403e, 0x293539, 0x3f415e,
                                    0x342e37, 0x625241, 0x734735, 0x293031, 0x2d5847, 0x324a59};
        uint32_t key = signSeed(index);
        float y = bottom + .5f * h;
        if (!close(y, luminous ? 231.f : 153.f))
            return;
        float depth = std::min(p.depth, .29f + .16f * fraction(key >> 10));
        mount(x, y, w + .155f, h + .157f, depth - .055f, iron, Metal);
        if (luminous) {
            // Adjacent primary and secondary displays get different
            // programmes. Vary the seed in steps of sixteen so lettering
            // stays fixed. Each step advances the shader hash by ~1/9 turn.
            uint32_t theme = (p.word + 2u * (index & 1u)) & 7u;
            key |= display;
            for (int i = 0; i < 9 && ((key * 0x9e3779b9u) >> 29u) != theme; ++i)
                key = ((key + 16u) & 0x1fffffffu) | display;
        }
        mount(x, y, w, h, depth, colors[(key >> 7) % 12], Sign, key);
        if (close(y, 62) && w > 3) {
            float edge = bottom - .106f;
            mount(x, edge, w + .19f, .071f, depth - .011f, 0x585856, Metal);
            int bolts = int(w / 2);
            for (int j = 0; j < bolts; ++j)
                mount(x + w * ((j + .5f) / bolts - .5f), edge - .056f, .105f, .101f, depth - .046f, iron,
                      Metal);
        }
    }
    // In a narrow street a projecting blade faces people approaching along
    // the pavement. Both faces are readable. Each bracket crosses its spine.
    void blade(float x, float bottom, float h, float depth, int stack, uint32_t salt) {
        float width = depth - .23f;
        if (!close(bottom + .5f * h, 175))
            return;
        float midpoint = depth - .5f * width;
        int braces = std::max(2, int(std::ceil(h / 4)) + 1);
        for (int j = 0; j < braces; ++j)
            mount(x, bottom + h * (.055f + .89f * j / (braces - 1)), .085f, .096f, .36f, iron, Metal);
        m.box(x, b.floor + bottom + h * .5f, midpoint, width, h, .149f, iron, Metal, 0, true);
        constexpr uint32_t color[]{0x9e362f, 0x2d4b79, 0x5e4249, 0x28514a,
                                   0x84302f, 0x413b35, 0x445892, 0xb16c32};
        for (int j = 0; j < stack; ++j) {
            uint32_t key = signSeed(salt + uint32_t(j));
            float y = bottom + h * (j + .5f) / stack;
            auto flags = (h / stack > width * 1.38f ? vertical : 0u);
            m.box(x, b.floor + y, midpoint, width - .062f, h / stack - .094f, .185f, color[(key >> 16) % 8],
                  Sign, flags | key, true);
        }
    }
    bool signage() {
        if (!p.street || grid.factory || p.depth < .29f || grid.floors < 2)
            return false;
        float bottom = grid.rise + .38f, h = grid.eaves - bottom - .66f;
        if (h < 1.34f)
            return false;
        const bool japan = area.style == Japan;
        const uint32_t variant = (p.seed >> 6) % 8;
        if (area.lights && p.width > 3.7f && p.seed % 4 != 1 && (!japan || variant == 0)) {
            float w = p.width - .71f, x = p.width * .5f;
            float available = std::min(h, japan ? 9.f : 24.f);
            // Most of the video area sits on one main screen. Some narrow
            // tall sites carry a second tenancy or a shorter horizontal band.
            float high =
                std::min(available, std::clamp(w * (.45f + 1.21f * fraction(p.seed >> 11)), 3.42f, 16.8f));
            if (variant % 3 == 0 && available > 7.4f) {
                float band = std::min(available * .28f, variant == 0 ? 1.32f : 4.7f);
                float top = std::min(high, available - band - .42f);
                displayBoard(x, bottom, w, band, 8, band > 1.8f);
                displayBoard(x, bottom + band + .42f, w, top, 9, true);
            } else if (variant % 3 == 1 && w > 7.f && available > 9.8f) {
                float column = w * (.20f + .16f * fraction(p.seed >> 17));
                float wide = w - column - .34f;
                float side = std::min(available, high + 1.3f);
                displayBoard(.355f + column * .5f, bottom, column, side, 10, true);
                displayBoard(p.width - .355f - wide * .5f, bottom, wide, high, 11, true);
            } else {
                displayBoard(x, bottom, w, high, 12, true);
            }
            return true;
        }
        if (!japan || apartments() || (!area.lights && (grid.home || p.seed % 5 == 0)) || p.depth < .61f)
            return false;
        float outer = std::min(p.depth, .96f + .54f * fraction(p.seed >> 18));
        bool left = p.seed % 2;
        float x = left ? .27f : p.width - .27f;
        h = std::min(h, area.lights ? 13.4f : 6.4f);
        blade(x, bottom, h, outer, area.lights && variant > 3 ? std::clamp(int(h / 2.2f), 1, 5) : 1, 1);
        if (area.lights && p.width > 5.4f) {
            if (variant % 2 == 0)
                blade(p.width - x, bottom, h * .81f, .84f * outer, std::clamp(int(h / 2.5f), 1, 4), 6);
            float band = std::clamp(h * .127f, .62f, 1.32f);
            for (int i = 0; i < 3 && i * grid.rise + band < h && i < int(variant % 3) + 1; ++i)
                displayBoard(p.width * .5f, bottom + i * grid.rise, p.width - 1.25f, band, 10 + i, false);
        }
        return area.lights;
    }
    bool apartments() const {
        return area.style == Japan && !grid.glass && !area.lights && grid.eaves < 48.f &&
               (grid.home ? p.depth > .56f && (p.street || (p.seed & 3u) != 0u)
                          : p.depth > .85f && p.seed % 3 == 0);
    }
    // Flower boxes sit on top of the outside rail with the foliage inside
    // the balcony footprint. The leaf clusters use the same instance size
    // as a box. Vary the gaps, heights and pigmentation by opening.
    void planter(float x, float y, float d, float width, uint32_t seed) {
        if (d < .35f || !close(y, 57))
            return;
        float depth = d - .123f;
        m.box(x, b.floor + y + .067f, depth, width, .174f, .219f, (seed & 8u) ? 0x965c40 : 0x605344, Timber);
        for (int i = 0; i < 4; ++i) {
            auto variety = recipe((uint64_t(seed) << 32) | i);
            float h = .195f + .24f * fraction(variety >> 15);
            float dx = width * ((i + .45f + fraction(variety >> 6) * .1f) * .25f - .5f);
            m.box(x + dx, b.floor + y + .121f + h * .40f, depth, width * .315f, h, .234f,
                  (variety & 2u) ? 0x526033 : 0x405234, Foliage, (variety & ~7u) | (seed & 7u));
        }
    }
    void compressor(float x, float y, float d) {
        // Split-system condenser, isolating feet and protective pipe cover.
        mount(x, y, .77f, .486f, d, 0xc4c3ba, Condenser);
        if (!close(y, 35))
            return;
        for (float dx : {-.246f, .246f})
            mount(x + dx, y - .265f, .056f, .053f, d + .025f, zinc, Metal);
        mount(x - .415f, y + .206f, .064f, .721f, .095f, 0xb9b8ae, Metal);
    }
    void gallery(float x, float y, float w, float d, bool escape, bool concrete) {
        // The slab bears on the wall. Return rails and intermediate posts
        // remain at medium distance after the slender pickets disappear.
        float slab = escape ? .096f : .161f;
        mount(x, y - .5f * slab, w, slab, d, escape ? iron : trim, escape ? Iron : Stone);
        if (!close(y, 111) && !escape)
            return;
        float left = x - w * .5f + .051f, right = x + w * .5f - .051f, edge = d - .049f;
        uint32_t color = concrete ? 0x7d8282 : iron;
        constexpr float top = .966f;
        float base = concrete ? .70f : .11f;
        if (concrete) {
            bool screen = (b.seed & 0x800u) == 0;
            m.box(x, b.floor + y + .36f, edge, w - .04f, .73f, .084f, screen ? 0x687377 : trim,
                  screen ? Metal : Stone);
            if (close(y, 67)) {
                // A partition between adjacent apartments. Its underside
                // meets this slab and its top clears the next slab.
                for (int j = 2; j < p.bays; j += 2) {
                    float h = std::min(grid.rise - .24f, grid.eaves - y - .24f);
                    if (h > 1.6f)
                        mount(j * grid.bay, y + .5f * h, .076f, h, edge, 0xb1b1a9);
                }
                auto seed = recipe((uint64_t(p.seed) << 32) | uint32_t(y * 8));
                float u = left + .61f;
                if (seed % 3 != 1)
                    compressor(u, y + .28f, .34f);
                if ((seed & 0x800u) && w > 3)
                    planter(right - .71f, y + top, d, .94f, seed);
            }
        }
        for (float h : {top, base}) {
            m.box(x, b.floor + y + h, edge, w - .048f, .048f, .051f, color, Iron);
            for (float end : {left, right})
                mount(end, y + h, .048f, .048f, edge, color, Iron);
        }
        bool pickets = close(y, 58) && !concrete;
        int intervals = int(std::ceil((right - left) / 1.27f));
        bool ornate = pickets && !escape && close(y, 43);
        int divisions =
            pickets ? std::max(1, int(std::ceil((right - left) / intervals / (ornate ? .323f : .164f)))) : 1;
        int n = intervals * divisions;
        for (int j = 0; j <= n; ++j) {
            bool post = j % divisions == 0;
            float u = left + (right - left) * float(j) / n;
            float thickness = post ? .044f : .018f;
            float low = post ? 0 : base;
            m.box(u, b.floor + y + .5f * (top + low), edge, thickness, top - low, .043f, color, Iron);
            if (ornate && j < n) {
                float pitch = (right - left) / n;
                m.box(u + .5f * pitch, b.floor + y + .462f, edge, pitch, .714f, .034f, color, Scroll);
            }
        }
        if (pickets) {
            for (float end : {left, right}) {
                for (float z = .14f; z < edge - .07f; z += .168f)
                    m.box(end, b.floor + y + .5f * (top + base), z, .028f, top - base, .025f, color, Iron);
                if (!escape && d > .57f)
                    mount(end, y - .27f, .18f, .24f, d * .67f, trim);
            }
            if (ornate)
                m.box(x, b.floor + y + .814f, edge, w - .067f, .031f, .039f, iron, Iron);
        }
    }
    void fireEscape(float first) {
        float rise = grid.rise;
        float width = std::min(p.width - .29f, std::max(rise + .65f, 2.03f * grid.bay));
        int pair = std::clamp(p.bays / 2, 1, p.bays - 1);
        float x = std::clamp(pair * grid.bay, .12f + width * .5f, p.width - .12f - width * .5f);
        float d = std::min(p.depth, 1.12f);
        uint32_t slope = p.seed | 1u;
        float sign = (slope & ascending) ? 1.f : -1.f;
        for (int k = 1; k < grid.floors; ++k) {
            float y = first + (k - 1) * rise;
            gallery(x, y, width, d, true, false);
            if (k + 1 >= grid.floors)
                break;
            float center = b.floor + y + .5f * rise;
            for (float z : {.18f, d - .21f})
                m.box(x, center, z, rise, .109f, .06f, iron, Stringer, slope);
            m.box(x, center + .83f, d - .21f, rise, .043f, .043f, iron, Stringer, slope);
            for (int j = 0; j <= 4; ++j) {
                float offset = rise * (j * .25f - .5f);
                m.box(x + offset, center + sign * offset + .413f, d - .21f, .041f, .83f, .04f, iron, Iron);
            }
            if (close(y, 63)) {
                int steps = int(std::ceil(rise / .205f));
                for (int j = 1; j < steps; ++j) {
                    float offset = rise * (float(j) / steps - .5f);
                    m.box(x + offset, center + sign * offset, .5f * (d - .03f), .21f, .043f, d - .34f, iron,
                          Iron);
                }
            }
        }
    }

    void piers(float rise, float roof) {
        if (!p.street || p.bays < 2 || grid.floors < 3 || !close(std::clamp(eye, 0.f, roof), 99))
            return;
        float y0 = rise + .084f, y1 = roof - .32f;
        int skip = castIron() ? 1 : area.style == Paris ? 3 : 2;
        for (int j = 1; j < p.bays; j += skip) {
            float w = .177f * grid.bay, x = j * grid.bay;
            mount(x, .5f * (y0 + y1), w, y1 - y0, .094f, trim, Moulding);
            mount(x, y0 + .116f, w + .15f, .242f, .157f, trim);
            mount(x, y1 - .125f, w + .195f, .274f, .142f, trim);
            if (close(y1, 58))
                mount(x, y1 - .279f, w + .067f, .052f, .12f, frame);
        }
    }

    void chaletFloor(int k) {
        // Deep stained boards between the slab and the rail. Keep the
        // canopy, end rails and projecting beam tails inside this parcel.
        float y = k * grid.rise + .102f, width = p.width - .25f, mid = p.width * .5f;
        float d = std::min(1.36f, p.depth);
        if (d < .56f || !close(y, 122))
            return;
        mount(mid, y - .094f, width, .19f, d, frame, Timber);
        float edge = d - .063f;
        m.box(mid, b.floor + y + .54f, edge, width - .04f, .756f, .067f, frame, Timber);
        m.box(mid, b.floor + y + .938f, edge, width, .075f, .121f, 0x79553c, Timber);
        for (float end : {.187f, p.width - .187f})
            mount(end, y + .51f, .087f, .829f, edge, frame, Timber);
        if (!close(y, 75))
            return;
        for (int j = 0; j <= p.bays; ++j) {
            float x = .22f + (width - .19f) * j / p.bays;
            m.box(x, b.floor + y + .456f, edge, .118f, .912f, .124f, frame, Timber);
            mount(x, y - .281f, .165f, .196f, d, frame, Timber);
            if (j == p.bays)
                continue;
            auto key = recipe((uint64_t(p.seed) << 32) | (k * 8 + j));
            if (key % 5 != 0)
                planter(x + (width - .19f) / (2 * p.bays), y + .94f, d, 1.23f, key & ~2u);
        }
    }
    void oriel(float x, float y, float width, uint32_t key) {
        // The two splayed returns meet both the wall and the centre sash.
        // The vertex shader uses the same mitre on the sill and head.
        float d = std::min(.775f, p.depth - .053f);
        float h = grid.rise * .93f;
        mount(x, y + .5f * h, width, h, d, trim, BayGlass, key);
        mount(x, y + .063f, width + .073f, .127f, d + .041f, frame, BayTrim);
        mount(x, y + h - .027f, width + .096f, .174f, d + .052f, trim, BayTrim);
        if (close(y, 55)) {
            mount(x, y + .207f * h, width + .059f, .085f, d + .033f, trim, BayTrim);
            mount(x, y + h - .175f, width + .033f, .109f, d + .023f, frame, BayTrim);
        }
    }
    void shutters(float x, float y, float head) {
        // Leave room for the neighbouring pair on a shared pier. Wide
        // ribbon windows have too little wall left for open shutters.
        float half = grid.opening * grid.bay;
        float w = std::min(.43f, std::min({x, p.width - x, .5f * grid.bay}) - half - .09f);
        if (w < .206f || !close(y, 74))
            return;
        constexpr uint32_t colors[]{0x455945, 0x686955, 0x3f5050, 0x55463a, 0x3d5348, 0x7a7568};
        uint32_t color = colors[(b.seed >> 13) % 6];
        for (float side : {-1.f, 1.f})
            mount(x + side * (half + .5f * w + .045f), (y + head) * .5f, w, head - y + .089f, .099f, color,
                  Shutter);
    }

    // The true mullion pitch remains the same for all systems. Full
    // height fins and slab edges cast shadows on the glass behind them.
    void curtainWall(float rise, float roof) {
        if (p.depth < .093f || grid.floors < 2 || !close(std::clamp(eye, rise, roof), 129))
            return;
        auto model = architecture::curtainType(area.style, b.seed);
        bool fin = model == architecture::Fins, ribbon = model == architecture::Ribbon;
        if (model == architecture::Unitized && !p.street)
            return;
        uint32_t metal = model == architecture::Bronze ? 0x544943 : frame;
        uint32_t slab = (b.seed & 1024u) ? 0xaaa699 : 0x7d8382;
        for (int j = 1; j < p.bays; ++j) {
            bool main = fin || (model == architecture::Framed && j % 3 == 0);
            float w = main ? grid.bay * .128f : .073f;
            float d = main ? .288f : .121f;
            mount(j * grid.bay, .5f * (roof + rise), w, std::max(.1f, roof - rise - .23f), d,
                  fin ? slab : metal, fin ? Stone : Metal);
        }
        if (ribbon || model == architecture::Framed) {
            int lo = std::max(2, int((eye - 107) / rise));
            int hi = std::min(grid.floors, int((eye + 107) / rise) + 1);
            for (int k = lo; k < hi; ++k) {
                if (!close(k * rise, 107))
                    continue;
                mount(.5f * p.width, k * rise, p.width - .054f, ribbon ? .382f : .104f,
                      ribbon ? .228f : .107f, ribbon ? slab : metal, ribbon ? Stone : Metal);
            }
        }
    }

    void build(bool entries = true) {
        float roof = grid.eaves, rise = grid.rise, bay = grid.bay;
        float left = p.left ? .06f : 0.f, right = p.width - (p.right ? .06f : 0.f);
        float middle = .5f * (left + right), length = right - left;
        bool classic = grid.period;
        // Exposed terraces carry their sills and heads in the brickwork.
        // A full-height stone order belongs to a grander street wall.
        bool stock = area.style == Britain && grid.home && architecture::wallOf(b) == architecture::Brick;
        bool loft = castIron() && grid.opening < .36f;
        bool villa = area.style == Italy && roof < 36.f && !grid.glass;
        if (stock && close(roof, 114)) {
            float alignment = std::abs(p.tangent.x * b.axes.x + p.tangent.z * b.axes.y);
            if (alignment > .94f) {
                constexpr uint32_t gutter = 0x3a3835;
                mount(middle, roof - .231f, length, .101f, .193f, gutter, Metal);
                if (close(roof * .5f, 65)) {
                    float x = p.left ? .107f : right - .133f;
                    mount(x, roof * .5f - .124f, .087f, roof - .21f, .117f, gutter, Metal);
                    for (int i = 0; i < grid.floors; ++i)
                        mount(x, rise * (i + .38f), .126f, .069f, .132f, iron, Iron);
                }
            }
        } else if (!stock && close(roof, 194)) {
            mount(middle, roof - .065f, length, .13f,
                  area.chalet                  ? .84f
                  : (classic || loft || villa) ? .41f
                                               : .23f,
                  grid.glass || area.chalet ? frame : trim, area.chalet ? Timber : Stone);
            if (!grid.glass && close(roof, 95))
                mount(middle, roof - .222f, length - .05f, .177f, .238f, frame, Moulding);
            if ((classic || loft || villa || area.chalet || area.bayHouse) && close(roof, 77)) {
                for (int j = 0; j < p.bays; ++j) {
                    float x = bay * (j + .5f);
                    for (float s : {-1.f, 1.f}) {
                        float u = x + s * .341f * bay;
                        mount(u, roof - .23f, .132f, .222f, area.chalet ? .74f : .314f,
                              area.chalet ? frame : trim, area.chalet ? Timber : Moulding);
                    }
                }
            }
        }
        if (grid.factory)
            return;
        if (entries)
            shops();
        bool screen = signage();
        if (grid.glass) {
            if (!screen)
                curtainWall(rise, roof);
            return;
        }
        if (clapboard() && close(roof * .5f, 104)) {
            if (p.left)
                mount(.071f, roof * .5f, .134f, roof, .094f, trim, Timber);
            if (p.right)
                mount(p.width - .071f, roof * .5f, .134f, roof, .094f, trim, Timber);
        }
        if (!stock && !clapboard() && grid.floors > 1 && close(rise, 153))
            mount(middle, rise + .034f, length, .127f, .221f, classic ? trim : frame);
        if (screen)
            return;
        if ((classic && !stock) || loft)
            piers(rise, roof);
        float sill = (.54f - (classic ? .303f : grid.home ? .282f : .311f)) * rise;
        float head = rise * 1.08f - sill;
        bool fire = loft && p.width > rise + 1.05f && p.bays >= 2 && p.depth > .82f && p.seed % 100 < 44;
        if (fire && close(.5f * roof, 108))
            fireEscape(rise + sill - .038f);
        bool flats = apartments();
        float win = ((classic && !stock ? .262f : grid.opening) * 2 + .07f) * bay;
        int start = std::max(0, int((eye - 135) / rise));
        int end = std::min(grid.floors, int((eye + 135) / rise) + 1);
        for (int k = start; k < end; ++k) {
            if (!k && (!grid.home || p.street))
                continue;
            float y = k ? k * rise + sill : (.54f - .282f) * rise;
            if (k && grid.home && area.style == Japan)
                y = (k + .09f) * rise;
            bool balcony = classic && area.style == Paris && k > 0 && p.depth > .5f && grid.floors >= 3 &&
                           (k == (grid.floors > 4 ? 2 : 1) || (grid.floors >= 5 && k == grid.floors - 1));
            if (k && area.chalet)
                chaletFloor(k);
            if (k && (loft || villa || (classic && !stock)) && close(y, 91)) {
                float band = k * rise;
                if (k > 1)
                    mount(middle, band, length, loft ? .226f : .104f, loft ? .212f : .116f, trim, Moulding);
                if ((loft || balcony) && close(y, 58))
                    mount(middle, band + .123f, length, .079f, .243f, trim);
            }
            if ((balcony || (flats && k > 0)) && close(y, 135)) {
                float depth = std::min(p.depth, flats ? 1.06f : .79f);
                gallery(p.width * .5f, y - .036f, p.width - .31f, depth, false, flats);
                if (flats) {
                    if (grid.home && close(y, 78)) {
                        // A thin canopy sits above each sliding sash.
                        float hood = std::min(roof - .249f, (k + .866f) * rise);
                        mount(middle, hood, length - .05f, .109f, depth * .49f, frame, Metal);
                        if (depth > .7f && p.bays > 1 && (p.seed & 1u))
                            planter(.65f * bay, y + .938f, depth, .804f, p.seed);
                        // A slatted privacy screen returns to the wall
                        // at one end of the shared balcony.
                        float x = p.seed & 2u ? .241f : p.width - .241f;
                        mount(x, y + .479f, .068f, .959f, depth - .049f, frame, Metal);
                        if (close(y, 49) && (p.seed & 4u)) {
                            for (int row = 0; row < 6; ++row)
                                mount(x, y + 1.09f + .118f * row, .041f, .069f, depth - .078f, frame, Metal);
                            m.box(x, b.floor + y + .896f, depth - .111f, .066f, 1.836f, .063f, frame, Metal);
                        }
                    }
                    continue;
                }
            }
            if (!close(y, (classic || area.bayHouse || villa) ? 104 : 72))
                continue;
            for (int j = 0; j < p.bays; ++j) {
                float x = (j + .5f) * bay;
                float width = std::min(k || stock || clapboard() ? win : .62f * bay,
                                       2.f * (std::min(x, p.width - x) - .084f));
                auto key = recipe((uint64_t(p.seed) << 32) | (k * 8 + j));
                if (k && area.bayHouse && p.street && p.depth > .49f && p.bays >= 2 &&
                    (j == 0 || (j == p.bays - 1 && p.bays > 2))) {
                    float w = std::min(.95f * bay, 2.f * (std::min(x, p.width - x) - .117f));
                    oriel(x, k * rise + .016f, w, key);
                    continue;
                }
                if (k && (area.chalet || (villa && b.seed % 4 != 0)))
                    shutters(x, y, k * rise + head);
                if (!fire && !balcony)
                    mount(x, y - .073f, width, .128f, classic ? .188f : .125f, trim);
                if (k && (classic || loft || villa) && close(y, 72)) {
                    float top = k * rise + head + .084f;
                    if (!villa && !stock && close(y, 52)) {
                        for (float side : {-1.f, 1.f})
                            mount(x + side * ((classic ? .262f : grid.opening) * bay + .044f),
                                  .5f * (y + top), .086f, top - y + .02f, .071f, trim);
                    }
                    if (top + .16f < roof - .33f) {
                        if (!stock || b.seed % 3u != 0)
                            mount(x, top, width, stock ? .113f : .149f, stock ? .086f : .138f, trim,
                                  Moulding);
                        if (!stock && close(top, 40) && (area.style == Britain || (b.seed & 4u)))
                            mount(x, top + .052f, .21f, .278f, .172f, pale);
                    }
                    if (balcony && close(y, 57)) {
                        float d = std::min(p.depth, .79f);
                        mount(x, y - .314f, .18f, .26f, .68f * d, trim, Moulding);
                        if (key % 4 == 0)
                            planter(x, y + .93f, d, .92f, key >> 5);
                    } else if (villa && p.depth > .59f && (j + int(b.seed % 3)) % 3 == 1) {
                        float d = std::min(p.depth, .89f);
                        gallery(x, y - .036f, width, d, false, false);
                        if (key % 3)
                            planter(x, y + .93f, d, .94f, key >> 6);
                    } else if (area.style == Paris && !balcony && p.depth > .27f && close(y, 36) &&
                               (b.seed & 7u) != 7u)
                        gallery(x, y + .018f, width - .05f, .255f, false, false);
                }
                if (area.style == Japan && p.depth > .35f && k > 0 && close(y, 54) && key % 5 == 1)
                    compressor(x + .14f * bay, y - .337f, .323f);
            }
        }
    }
};

uint32_t mixPaint(uint32_t a, uint32_t b, unsigned weight) {
    uint32_t out = 0;
    for (unsigned offset : {0u, 8u, 16u}) {
        unsigned x = a >> offset & 255u, y = b >> offset & 255u;
        out |= ((x * (8 - weight) + y * weight) / 8) << offset;
    }
    return out;
}

// A fitted front replaces the planar window grid only on unobstructed
// street walls. It uses the real outline, sill datum at the pavement and
// original eaves. Returns and party walls keep the surveyed volume.
struct PaintedFront {
    Front& front;
    Terrain terrain;
    uint32_t body, casing, accent, door;
    bool ornate;
    float base, height, plinth;
    int storeys;
    bool steiner;

    float ground(float x, float d) const {
        const auto& p = front.p;
        return bayGround(terrain, p.start + p.tangent * x + normal(p.tangent) * d) - base;
    }
    bool close(float y, float range) const { return front.close(y + base - front.b.floor, range); }
    void fixed(float x, float y, float width, float h, float depth, uint32_t rgb, Material kind,
               uint32_t key = 0) const {
        front.m.fixed(x, base + y, width, h, std::min(depth, front.p.depth), rgb, kind, key);
    }

    // Stairs always climb from a measured pavement height. Model the
    // treads as solid steps and incline the rail at their actual pitch.
    float entrance(float x, float width, float bottom) const {
        const auto& p = front.p;
        float reach = std::min(p.depth - .15f, 4.39f);
        float landing = std::min(reach, .76f + .20f * fraction(p.seed >> 12));
        float tread = .274f + .023f * fraction(p.seed >> 17);
        int flight = steiner ? 11 : ornate ? int((p.seed >> 12) % 13) : int((p.seed >> 11) % 4);
        int steps = std::min(int((reach - landing) / tread), flight);
        float stairW = std::min(1.72f + .28f * fraction(p.seed >> 6), width - .10f);
        float dw = std::clamp(stairW - .44f, .83f, 1.30f);
        float half = stairW * .5f;
        float doorGround = std::max(ground(x - half, .18f), ground(x + half, .18f));
        float run = 0, rise = 0, threshold = 0;
        for (;;) {
            run = tread * steps;
            float left = ground(x - half, landing + run), right = ground(x + half, landing + run);
            float foot = std::max(left, right);
            threshold = std::max(doorGround + .09f, foot + .115f + steps * .174f);
            rise = steps ? (threshold - foot - .115f) / steps : 0.f;
            if (!steps ||
                (rise < .213f && threshold + 2.93f < height && threshold - doorGround < plinth + .20f)) {
                bottom = std::min({bottom, left - .24f, right - .24f, doorGround - .28f});
                break;
            }
            --steps;
        }
        float h = std::min(2.32f, height - threshold - .53f);
        uint32_t stone = (p.seed & 0x200u) ? 0xab9f91 : 0x989894;
        auto& m = front.m;
        if (close(1, 104)) {
            fixed(x, .5f * (bottom + threshold), stairW, threshold - bottom, landing, stone, Stone);
            for (int i = 0; i < steps; ++i) {
                float top = threshold - rise * (i + 1);
                m.box(x, base + .5f * (bottom + top), landing + tread * (i + .5f), stairW, top - bottom,
                      tread + .001f, stone, Stone);
                if (close(top, 37))
                    m.box(x, base + top - .017f, landing + tread * (i + 1), stairW - .051f, .039f, .053f,
                          0xb7ad9c, Stone);
            }
            if (steps >= 3) {
                auto slope = uint32_t(std::lround(rise / tread * 1024));
                for (float s : {-1.f, 1.f}) {
                    float rail = x + s * (half - .072f);
                    float upper = threshold + .83f;
                    float lower = upper - rise * steps;
                    fixed(rail, upper, .089f, .084f, landing + .035f, casing, Moulding);
                    m.box(rail, base + .5f * (upper + lower), landing + .5f * run, run, .081f, .102f, casing,
                          StairRail, slope, true);
                    m.box(rail, base + .5f * (upper + lower) - .70f, landing + .5f * run, run, .29f, .135f,
                          accent, StairRail, slope, true);
                    if (ornate) {
                        float top = .5f * (upper + lower) - .79f;
                        uint32_t paint = mixPaint(body, accent, 5);
                        float edge = x + s * (half + .012f);
                        m.box(edge, base + .5f * (top + bottom), landing + .5f * run, run, top - bottom,
                              .083f, paint, StairCheek, slope, true);
                        fixed(edge, .5f * (bottom + threshold), .083f, threshold - bottom, landing, paint,
                              Stone);
                    }
                    for (int i = 0; i <= steps; ++i) {
                        bool post = i == 0 || i == steps;
                        if (!post && !close(1, 55))
                            continue;
                        float y = upper - rise * i;
                        float d = landing + i * tread;
                        float w = post ? .149f : .047f;
                        m.box(rail, base + y - .427f, d, w, post ? 1.06f : .82f, w, post ? accent : casing,
                              Timber);
                        if (post)
                            m.box(rail, base + y + .105f, d, .195f, .078f, .195f, casing, Moulding);
                    }
                }
            }
        }
        float head = threshold + h;
        fixed(x, threshold + .5f * h, dw, h, .082f, door, Entrance, doorPanel | p.seed);
        for (float side : {-1.f, 1.f}) {
            float jamb = x + side * (dw * .5f + .077f);
            fixed(jamb, threshold + .5f * h, .146f, h + .086f, .161f, casing, Moulding);
            if (close(head, 56)) {
                fixed(jamb, threshold + .125f, .18f, .25f, .194f, accent, Moulding);
                fixed(jamb, head - .028f, .20f, .15f, .226f, accent, Moulding);
            }
        }
        fixed(x, head + .095f, dw + .40f, .167f, .205f, accent, Frieze);
        bool hood = ornate && (steiner || p.seed % 4 != 1) && head + .92f < height && landing > .51f &&
                    close(head, 98);
        fixed(x, head + .213f, dw + .52f, .089f, hood ? landing : .42f, casing, Moulding);
        if (hood) {
            if (!steiner)
                fixed(x, head + .525f, dw + .48f, .55f, landing - .08f, accent, Pediment);
            else
                fixed(x, head + .32f, dw + .62f, .105f, landing + .071f, casing, Moulding);
            for (float side : {-1.f, 1.f}) {
                float u = x + side * (half - .094f);
                float d = landing - .134f;
                float lower = threshold + (steps >= 3 ? .78f : .0f);
                m.box(u, base + .5f * (head + .18f + lower), d, .126f, head + .18f - lower, .126f, casing,
                      Moulding);
                m.box(u, base + head + .095f, d, .217f, .153f, .214f, accent, Moulding);
            }
        }
        if (close(threshold, 46)) {
            fixed(x, threshold + .855f, .273f, .057f, .115f, 0xb69863, Metal);
            fixed(x + .348f * dw, threshold + 1.13f, .047f, .258f, .134f, 0xb5975e, Metal);
            fixed(x, threshold + .025f, dw, .048f, .218f, accent, Timber);
        }
        return head + (hood ? (steiner ? .38f : .81f) : .26f);
    }

    void sash(float x, float y, float w, float h, uint32_t seed) const {
        fixed(x, y + .5f * h, w, h, .108f, casing, Sash, seed);
        fixed(x, y - .043f, w + .14f, .117f, .215f, casing, Moulding);
        if (close(y, 76)) {
            for (float side : {-1.f, 1.f})
                fixed(x + side * (w * .5f + .019f), y + .5f * h, .093f, h, .143f, casing, Moulding);
            fixed(x, y + h + .063f, w + .14f, .135f, .148f, accent, Moulding);
            if (ornate)
                fixed(x, y + h + .15f, w + .22f, .067f, .24f, casing, Moulding);
        }
    }

    void oriel(float x, float y, float w, float rise, int level, uint32_t seed) const {
        float d = std::min(front.p.depth - .083f, .715f + .21f * fraction(front.b.seed >> 13));
        float cap = level + 1 == storeys ? .24f : .045f;
        float h = rise - cap;
        fixed(x, y + .5f * h, w, h, d, body, BayGlass, seed);
        fixed(x, y + .038f, w + .085f, .134f, d + .051f, accent, BayTrim);
        fixed(x, y + h - .036f, w + .102f, .137f, d + .068f, casing, BayTrim);
        if (close(y, 99)) {
            fixed(x, y + .184f * h, w + .054f, .095f, d + .048f, casing, BayTrim);
            fixed(x, y + h - .173f, w + .067f, .104f, d + .046f, accent, BayTrim);
        }
        if (close(y, 62)) {
            // Follow the exact splay in facade.vert to seat the face beads.
            float edge = .5f * w - std::min(.235f * w, (d + front.m.inset) * .73f);
            if (level == 0 && front.p.depth > d + .24f && seed % 3 == 1)
                front.planter(x, base - front.b.floor + y + .19f * h, d + .22f, std::min(1.45f, edge * 1.61f),
                              seed >> 3);
            for (float side : {-1.f, 1.f}) {
                float col = x + side * (edge - .023f);
                front.m.box(col, base + y + .541f * h, d, .096f, .70f * h, .087f, casing, Moulding);
                if (ornate) {
                    front.m.box(col, base + y + .856f * h, d, .136f, .141f, .115f, accent, Moulding);
                    if (level == 0)
                        fixed(col, y - .162f, .14f, .306f, d - .022f, accent, Moulding);
                }
            }
        }
    }

    void cornice() const {
        const auto& p = front.p;
        float span = p.width - .12f, mid = .5f * p.width;
        fixed(mid, height - .109f, span, .207f, .41f, casing, Moulding);
        fixed(mid, height - .304f, span - .016f, .218f, .263f, accent, Frieze);
        if (close(height, 87)) {
            fixed(mid, height - .056f, span, .061f, .466f, accent, Moulding);
            fixed(mid, height - .431f, span - .03f, .068f, .255f, casing, Moulding);
            if (ornate) {
                int n = std::clamp(int(std::round(span / 1.44f)), 3, 10);
                for (int j = 0; j <= n; ++j)
                    fixed(.217f + (span - .314f) * float(j) / n, height - .31f, .153f, .349f, .365f, casing,
                          Moulding);
            }
        }
        if (steiner) {
            // A broad attic gable with an inset sash and a ridge finial.
            // Its short roof runs back over the front rooms.
            float h = span * .394f;
            float depth = std::min(p.depth, .615f);
            front.m.box(mid, base + height + .5f * h, (depth - 3.2f) * .5f, span, h, depth + 3.2f, body,
                        Pediment);
            front.m.box(mid, base + height + .478f * h, depth + .03f, .203f, h, .09f, casing, Moulding);
            fixed(mid, height + .395f * h, span * .265f, h * .50f, depth + .15f, casing, Sash, p.seed);
            fixed(mid, height + .115f * h, span * .30f, .114f, depth + .20f, accent, Moulding);
            fixed(mid, height + .67f * h, span * .30f, .111f, depth + .173f, casing, Moulding);
            front.m.box(mid, base + height + h + .083f, depth - .06f, .071f, .321f, .08f, accent, Timber);
        } else if (front.grid.gable && std::abs(p.width - 2 * front.b.axes.w) < .26f) {
            float h = architecture::roofRise(front.b);
            fixed(mid, height + .5f * h, span, h, .201f, accent, Pediment);
        } else if (ornate && p.width <= 9.1f && p.seed % 4 == 1) {
            float x = (p.seed & 32u) ? .32f * p.width : .68f * p.width;
            float w = std::min(.535f * p.width, 4.65f);
            fixed(x, height + .126f, w + .14f, .231f, .409f, casing, Moulding);
            fixed(x, height + .231f + .138f * w, w, .276f * w, .35f, accent, Pediment);
        }
    }

    void build(bool retail) const {
        const auto& p = front.p;
        float span = p.width, mid = .5f * span;
        float bottom = std::min({-.30f, ground(.07f, .15f) - .25f, ground(span - .07f, .15f) - .25f});
        // Cover the underlying generic panes with the actual siding and
        // a solid plinth, leaving a reveal at each end of a shared wall.
        fixed(mid, .5f * (bottom + plinth), span - .098f, plinth - bottom, .035f, retail ? accent : body,
              Stone);
        if (storeys)
            fixed(mid, .5f * (plinth + height), span - .098f, height - plinth, .038f, body, Siding,
                  ornate ? p.seed | ascending : p.seed & ~ascending);
        if (retail)
            fixed(mid, plinth - .005f, span - .115f, .151f, .18f, casing, Moulding);
        if (close(height * .52f, 95))
            for (float sign : {-1.f, 1.f})
                fixed(mid + sign * (mid - .139f), .5f * (height + bottom), .144f, height - bottom - .14f,
                      .124f, casing, Moulding);
        cornice();

        float primary = .68f * span, auxiliary = .226f * span;
        if (steiner || (p.seed & 32u)) {
            primary = span - primary;
            auxiliary = span - auxiliary;
        }
        float bayWidth = std::min(.535f * span, 4.65f);
        float entryWidth = std::min(.392f * span, 3.25f);
        float doorHead = 0;
        if (retail) {
            // Fit displays across the complete tenant instead of leaving
            // a clipped sliver of the old window grid at a shop division.
            Panel fit = p;
            fit.bays = std::clamp(int(std::lround(span / 2.51f)), 2, 6);
            auto grid = front.grid;
            grid.home = false;
            grid.rise = plinth;
            grid.bay = span / fit.bays;
            grid.floors = storeys + 1;
            auto b = front.b;
            b.floor = base;
            Front shop{front.m,
                       fit,
                       b,
                       front.area,
                       grid,
                       front.horizontal2,
                       front.eye + front.b.floor - base,
                       front.scale,
                       casing,
                       accent};
            shop.shops();
        } else {
            doorHead = entrance(auxiliary, entryWidth, bottom);
            float w = std::min(3.66f, bayWidth - .128f);
            float sill = std::max(ground(primary - .5f * w, .2f), ground(primary + .5f * w, .2f));
            float h = plinth - sill - .138f;
            fixed(primary, plinth - .025f, bayWidth + .113f, .142f, .182f, casing, Moulding);
            if (w >= 2.16f && h > 1.79f && (p.seed >> 4) % 5 != 0) {
                fixed(primary, sill + h * .5f, w, h, .080f, accent, Garage);
                if (close(sill, 84) && p.depth > .82f) {
                    // A horizontal garage threshold meets a sloping walk.
                    // Pack both outer heights in millimetres above or
                    // below the sill for the two triangles of the ramp.
                    float reach = std::min(p.depth - .123f, 1.78f);
                    float left = ground(primary - .5f * w, reach) - .034f;
                    float right = ground(primary + .5f * w, reach) - .034f;
                    float low = std::min({sill, left, right, bottom}) - .15f;
                    auto pack = [&](float y) {
                        return uint32_t(std::clamp(std::lround((y - sill) * 1000.f) + 32768L, 0L, 65535L));
                    };
                    front.m.box(primary, base + .5f * (low + sill), reach * .5f, w, sill - low, reach,
                                0xafaba3, Apron, pack(left) | (pack(right) << 16));
                }
                for (float sign : {-1.f, 1.f})
                    fixed(primary + sign * (.5f * w + .048f), sill + h * .5f, .105f, h, .148f, casing,
                          Moulding);
                fixed(primary, plinth - .151f, w + .19f, .074f, .187f, casing, Moulding);
            } else if (h > 1.13f) {
                sash(primary, sill + .39f, .78f * w, h - .58f, p.seed);
            }
            // Set a tub beside the flight, leaving the garage clear.
            float opening = std::abs(primary - auxiliary) - .5f * (std::min(entryWidth, 2.f) + w);
            if (opening > .256f && p.depth > 1.29f && close(1, 52) && (p.seed % 3 || steiner)) {
                float sign = primary > auxiliary ? 1.f : -1.f;
                float x = primary - sign * .5f * (w + opening);
                float y = ground(x, 1.01f);
                uint32_t clay = (p.seed & 256u) ? 0x8e513c : 0x60584b;
                float tub = std::min(.398f, opening - .025f);
                front.m.box(x, base + y + .161f, 1.01f, tub - .032f, .448f, tub - .032f, clay, Stone);
                front.m.box(x, base + y + .391f, 1.01f, tub, .091f, tub, clay, Moulding);
                for (int i = 0; i < 6; ++i) {
                    auto key = recipe((uint64_t(p.seed) << 32) | (i + 37));
                    float h = .41f + .52f * fraction(key);
                    float dx = (fraction(key >> 8) - .5f) * .232f;
                    float d = 1.01f + (fraction(key >> 16) - .5f) * .194f;
                    front.m.box(x + dx, base + y + .367f + .41f * h, d, .33f, h, .314f,
                                (key & 1u) ? 0x586736 : 0x374a2f, Foliage, key | 1u);
                }
            }
        }

        if (!storeys)
            return;
        float rise = (height - plinth) / storeys;
        for (int k = 0; k < storeys; ++k) {
            float y = plinth + k * rise;
            auto key = recipe((uint64_t(p.seed) << 32) | k);
            bool paired = (retail && span > 6.2f) || span > 9.15f;
            bool project = p.depth > .62f && (ornate || (front.b.seed % 5 != 2));
            auto windows = [&](float x, float w, uint32_t seed) {
                if (project && w > 1.82f)
                    oriel(x, y, w, rise, k, seed);
                else
                    sash(x, y + .235f * rise, .85f * w, .539f * rise, seed);
            };
            if (paired) {
                int count = std::clamp(int(std::lround(span / 4.51f)), 2, 4);
                float pitch = span / count;
                for (int i = 0; i < count; ++i) {
                    float x = (i + .5f) * pitch;
                    if (!retail && y + .20f * rise < doorHead && std::abs(x - auxiliary) < pitch * .52f)
                        continue;
                    windows(x, .782f * pitch, key ^ uint32_t(i * 4217));
                }
            } else {
                windows(primary, bayWidth, key);
                float bottomSash = std::max(y + .229f * rise, doorHead + .195f);
                float opening = y + .775f * rise - bottomSash;
                if (opening > .56f)
                    sash(auxiliary, bottomSash, std::min(1.87f, .72f * entryWidth), opening, key ^ 0x14a7u);
            }
        }
    }
};

void sanFrancisco(Front& front, Terrain terrain) {
    const auto& p = front.p;
    const auto& b = front.b;
    const auto& g = front.grid;
    float h = b.floor + g.eaves - p.ground;
    if (p.secondary) {
        front.build(false);
        return;
    }
    bool retail = p.retail && p.width >= 3.95f;
    bool house = front.area.bayHouse && p.left && p.right && p.width >= 4.13f && p.width <= 11.4f;
    if (g.factory || g.glass || p.depth < .47f || h > 17.2f || h < 4.55f || (!house && !retail)) {
        // Leave apartment and service walls without a commercial hint
        // unlabelled. Office glazing can still have a lobby.
        front.build(p.retail || g.glass || g.home);
        return;
    }
    if (!front.close(std::clamp(front.eye, 0.f, g.eaves), 176))
        return;
    // The western terraces also have garages and bays, generally with
    // smoother stucco and less carved millwork than the central streets.
    bool central = p.start.x > -2070 && p.start.x < 2060 && p.start.z < 5260 && p.start.z > -1490;
    int steiner = p.terrace;
    bool surveyed = b.equipment.w > 0 && architecture::regionOf(b) == architecture::California;
    bool ornate = steiner >= 0 || (surveyed ? architecture::wallOf(b) == architecture::Siding
                                            : (b.seed >> 10) % 10 < (central ? 8u : 2u));
    struct Paint {
        uint32_t body, casing, accent, door;
    };
    constexpr Paint palette[]{
        {0x9faaa4, 0xebe3ca, 0x3e5a53, 0x5d3431}, {0xc89981, 0xeee1c8, 0x733e38, 0x474e42},
        {0x98a8b0, 0xe3e1cf, 0x3b505e, 0x89442c}, {0xdfc991, 0xf0e3ba, 0x674e36, 0x394d45},
        {0x918da1, 0xe8dcc6, 0x4c4157, 0x59433b}, {0x9b9b77, 0xede1c6, 0x414c3f, 0x7e432e},
        {0xcebaaa, 0xeaddc4, 0x644c46, 0x514441}, {0x869797, 0xe7dfcf, 0x35484e, 0x8c522f},
        {0xc3ada4, 0xeee4d2, 0x693933, 0x463d40}, {0xc9cbc0, 0xede6d6, 0x535e62, 0x434843},
        {0xa8b9b8, 0xf6ead3, 0x366062, 0x513736}, {0xe0ceac, 0xebdfd0, 0x526353, 0x534236},
    };
    auto paint = palette[(b.seed >> 16) % std::size(palette)];
    float base = p.ground;
    if (steiner >= 0) {
        constexpr uint32_t body[]{0xcebb98, 0xbcc190, 0xe6cea0, 0xc58c84, 0xacbfbe, 0xe2c999};
        paint.body = body[steiner];
        paint.casing = 0xf0e5cf;
        h = b.center.y - base - .19f;
    }
    if (retail) {
        int bays = std::clamp(int(std::lround(p.width / 2.51f)), 2, 6);
        float x = ((p.seed >> 16) % uint32_t(bays) + .5f) * p.width / bays;
        Point door = p.start + p.tangent * x + normal(p.tangent) * .24f;
        base = bayGround(terrain, door) + .025f;
        h = b.floor + g.eaves - base;
    }
    float floor = retail ? std::clamp(.37f * h, 2.90f, 3.79f) : std::clamp(.273f * h, 1.86f, 2.54f);
    float pitch = ornate ? 3.28f + .61f * fraction(b.seed >> 5) : 3.21f;
    int levels = steiner >= 0 ? 2 : std::max(1, int(std::round((h - floor) / pitch)));
    if (retail && h < 5.58f) {
        floor = h - .17f;
        levels = 0;
    }
    PaintedFront home{
        front,        terrain,      mixPaint(b.paint, paint.body, surveyed ? 2 : ornate ? 6 : 3),
        paint.casing, paint.accent, paint.door,
        ornate,       base,         h,
        floor,        levels,       steiner >= 0};
    home.build(retail);
}

// Only fit stacks where the base, cap and pots are entirely supported. The
// circular exclusion also reserves the five boxes already made by city.vert.
// Attic windows meet the lower roof pitch, not the facade plane. Fit
// the complete cheeks, sill and lid inside the common part of the two
// mitres. Short returns and the synthetic courtyard bridge stay clear.
// At distance building_roofs.glsl keeps the same width and rhythm.
void roofTrim(Parts& m, const Building& b, std::span<const Point> ring, bool close) {
    using namespace architecture;
    auto section = Roofline::unpack(uint32_t(b.equipment.w));
    bool sloped = section.profile == Sloping || section.profile == Mansard;
    bool dormers = sloped && (b.paint & 0x30000000u) && (roofOf(b) == Zinc || roofOf(b) == Slate);
    bool parapet = !sloped && !(b.paint & 0x0b000000u) && !(b.paint & 0x30000000u);
    if ((!dormers && !parapet) || b.base > 0 || b.count > maxRoofEdges || b.center.y < 6.f)
        return;
    float eave = b.center.y - section.rise;
    float height = section.rise * (section.profile == Mansard ? Roofline::lowerPitch : 1.f);
    float knee = section.profile == Mansard ? section.knee() : 1.f;
    float tint = fraction(b.seed >> 20);
    size_t start = m.out.size();
    for (uint32_t i = 0; i < b.count && !m.overflow && m.out.size() - start < 180; ++i) {
        uint32_t j = (i + 1) % b.count;
        Point a = ring[i], c = ring[j], delta = c - a;
        float width = std::sqrt(squared(delta));
        if (width < 2.38f || width > 198.f)
            continue;
        auto left = neighbours(ring.data(), b.count, i, b.paint & joinedWall);
        if (left.next != j)
            continue;
        Point axis = delta * (1.f / width), outward = normal(axis);
        Parts edge{m.out, a, axis, m.parent, b.seed ^ (i * 7937u)};
        if (parapet) {
            // Raised coping on a service roof or an occupied terrace.
            float h = section.profile == Setback ? .641f : .29f + .137f * tint;
            uint32_t colour = wallOf(b) == Brick ? b.paint : 0x989591;
            edge.box(.5f * width, eave + h * .5f - .04f, -.126f, width - .211f, h + .081f, .251f, colour,
                     Stone);
            if (close)
                edge.box(.5f * width, eave + h, -.125f, width - .159f, .091f, .303f, 0xb2b1a9, Metal);
        } else {
            auto right = neighbours(ring.data(), b.count, j, b.paint & joinedWall);
            Point l = (inset(ring[left.previous], a, c, section.run) - a) * knee;
            Point r = (inset(a, c, ring[right.next], section.run) - c) * knee;
            float back = std::min(-dot(outward, l), -dot(outward, r));
            if (height <= 1.55f || back < .216f || back > 1.14f * height)
                continue;
            float low = std::max(0.f, dot(axis, l));
            float high = width + std::min(0.f, dot(axis, r));
            float span = std::round(width * 8.f) * .125f;
            int count = std::max(1, int(std::floor(span / (2.9f + .78f * tint))));
            float w = .411f + .099f * tint, h = std::min(.66f, height * .277f);
            float y = eave + .475f * height, face = std::min(.131f, back * .107f);
            for (int k = 0; k < count && !edge.overflow; ++k) {
                float x = span * (k + .5f) / count;
                if (x < low + w + .27f || x > high - w - .27f)
                    continue;
                uint32_t key = recipe((uint64_t(edge.seed) << 32) | uint32_t(k));
                float depth = back - face;
                edge.box(x, y, -face - depth * .5f, 2 * w + .272f, 2 * h + .216f, depth, 0x898986, Metal);
                edge.box(x, y + h + .123f, -.47f * back, 2 * w + .462f, .117f, back, 0x9e9f9b, Moulding);
                edge.box(x, y, -face, 2 * w + .114f, 2 * h + .18f, .049f, 0xd4cdc1, BayGlass, key);
                if (close) {
                    edge.box(x, y, -face + .034f, .058f, 2 * h + .116f, .052f, 0xdad5bf, Stone);
                    edge.box(x, y - h - .109f, -face, 2 * w + .338f, .132f, .19f, zinc, Moulding);
                }
            }
        }
        m.overflow |= edge.overflow;
    }
}

void chimney(Parts& m, const Building& b, const Layout& grid, std::span<const Point> ring, bool london) {
    if (grid.factory || grid.glass || b.base > 0 || b.axes.z < 2 || b.axes.w < 1.45f || b.center.y < 5 ||
        b.center.y > 34 || b.seed % 5 == 0)
        return;
    float x = (b.seed & 8u ? 1.f : -1.f) * std::max(.4f, b.axes.z - 1.32f);
    float d = grid.gable ? 0.f : (b.seed & 4u ? 1.f : -1.f) * std::max(.2f, b.axes.w - 1.17f);
    Point p = m.start + m.t * x + normal(m.t) * d;
    if (b.equipment.z > 1.7f &&
        squared(p - Point{b.equipment.x, b.equipment.y}) < square(b.equipment.z + .8f))
        return;
    bool inside = false;
    Point a = ring.back();
    for (auto c : ring) {
        if (distance2(p, a, c) < .69f)
            return;
        if ((a.z > p.z) != (c.z > p.z) && p.x < a.x + (c.x - a.x) * (p.z - a.z) / (c.z - a.z))
            inside = !inside;
        a = c;
    }
    if (!inside)
        return;
    float top = b.center.y + (london ? 1.12f : .76f) + .46f * fraction(b.seed >> 4);
    float bottom = b.center.y - architecture::roofRise(b) - .08f;
    m.box(x, .5f * (top + bottom), d, 1.17f, top - bottom, .56f, london ? 0x956857 : b.paint, Stone);
    m.box(x, top, d, 1.32f, .143f, .69f, 0x948575, Stone);
    for (float dx : {-.38f, 0.f, .38f}) {
        m.box(x + dx, top + .23f, d, .214f, .41f, .232f, london ? 0xaa6a50 : 0x877367, Stone);
        m.box(x + dx, top + .426f, d, .26f, .069f, .263f, 0x715749, Stone);
    }
}

struct Target {
    float range2, horizontal2;
    uint32_t panel, lot;
};
bool visible(const Frame& f, Point p, float y, float r) {
    auto along = [&](Float4 v) { return p.x * v.x + y * v.y + p.z * v.z; };
    float z = along(f.forwardTime);
    auto side = [&](Float4 v) { return std::abs(along(v)) <= z * v.w + r * std::sqrt(1 + v.w * v.w); };
    return z + r > f.viewport.w && side(f.rightTan) && side(f.upTan);
}
} // namespace

struct FacadeDetails::Cache : Neighbourhood {
    std::vector<Target> queue;
    void emit(std::span<const CityEntry>, const CityMap*, const Frame&, Terrain, float eye,
              std::vector<FacadePart>& out);
    Cache() {
        lots.reserve(1024);
        roads.reserve(768);
        outline.reserve(8192);
        panels.reserve(4096);
        queue.reserve(1024);
    }
    // The attic gables read as one skyline during a low flyby. Beyond
    // street range, cache a coarser version of the entire surveyed row
    // instead of losing one gable at a time at the neighbourhood edge.
    std::vector<FacadePart> terrace;
    bool terraceReady{}, grouped{};
    void distantTerrace(const Frame& f, Terrain terrain, std::vector<FacadePart>& out) {
        constexpr Point center{15, 1866};
        Point offset = center - Point{f.site.x, f.site.y};
        float distance = squared(offset) + square(f.eye.y - 70);
        float limit = std::clamp(.43f * f.viewport.y / f.upTan.w, 410.f, 920.f);
        grouped = distance > square(94) && distance < square(limit) && visible(f, offset, 70 - f.eye.y, 31);
        if (!grouped)
            return;
        if (!terraceReady) {
            Frame local = f;
            local.site.x = center.x;
            local.site.y = center.z;
            buildBay(local);
            for (uint32_t i = 0; i < panels.size() && !full; ++i) {
                auto& p = panels[i];
                if (bay::steiner(p.start + p.tangent * (.5f * p.width), p.tangent, p.width) < 0)
                    continue;
                auto& lot = lots[p.lot];
                surveyLot(i, terrain);
                if (p.terrace < 0 || p.secondary)
                    continue;
                const auto& b = lot.building;
                Parts m{terrace, p.start, p.tangent, lot.parent, p.seed, p.inset};
                Front front{m, p, b, lot.area, Layout(b), square(92), 4, 1, 0xe1daca, 0x6d7067};
                sanFrancisco(front, terrain);
            }
            terraceReady = true;
            baked = false;
        }
        grouped = !terrace.empty();
        out = terrace;
    }
    void invalidateBay() {
        terrace.clear();
        baked = terraceReady = grouped = false;
    }
    void gather(const CityMap* map, const Frame& f, float eye, Terrain terrain) {
        Point at = {f.site.x - anchor.x, f.site.y - anchor.z};
        queue.clear();
        for (uint32_t i = 0; !baked && i < lots.size(); ++i) {
            auto& lot = lots[i];
            uint32_t slot = lot.parent / maxVectorBuildings;
            const auto& b = lot.building;
            bool classic = b.paint & 0x30000000u;
            auto region = lot.area.style;
            if (!classic && region != NewYork && region != Japan && region != California && region != Italy)
                continue;
            if (!classic && (b.base > 0 || b.center.y < 6 || (b.paint & 0x0b000000u)))
                continue;
            if (map && map->transform[slot].w <= float(b.seed >> 16) * (1.f / 65536.f))
                continue;
            auto q = charts[slot]({b.center.x, b.center.z}) - at;
            float r2 = squared(q) + square(b.center.y - eye);
            if (r2 < square(151) && visible(f, q, b.center.y - eye, b.axes.z + b.axes.w + 4))
                queue.push_back({r2, squared(q), noPanel, i});
        }
        for (uint32_t i = 0; i < panels.size(); ++i) {
            auto& p = panels[i];
            if (p.depth == 0)
                continue;
            auto& l = lots[p.lot];
            uint32_t slot = baked ? 0 : l.parent / maxVectorBuildings;
            const auto& b = l.building;
            if (map && map->transform[slot].w <= float(b.seed >> 16) * (1.f / 65536.f))
                continue;
            Point mid = charts[slot](p.start + p.tangent * (p.width * .5f)) - at;
            float facing = -dot(mid, normal(p.tangent));
            if (facing < -.62f && eye < b.center.y)
                continue;
            float along = std::max(0.f, std::abs(dot(mid, p.tangent)) - .5f * p.width);
            float horizontal = square(facing) + square(along);
            float r2 = horizontal + square(std::clamp(eye, b.floor, b.center.y) - eye);
            if (r2 > square(reach))
                continue;
            float half = .5f * (b.center.y - b.floor);
            // A tower's spherical bound reaches well behind the camera.
            // Reject its entire vertical extent against the near plane.
            auto look = f.forwardTime;
            float ahead = mid.x * look.x + mid.z * look.z;
            float top = (look.y > 0 ? b.center.y : b.floor) - eye;
            if (ahead + top * look.y + p.width * .5f + 2.5f < f.viewport.w)
                continue;
            if (!visible(f, mid, b.floor + half - eye,
                         std::sqrt(half * half + .25f * square(p.width)) + 3.2f))
                continue;
            if (p.depth < 0) {
                if (baked && l.area.bayHouse)
                    surveyLot(i, terrain);
                else
                    surveyRun(p, terrain);
            }
            if (p.depth > 0 && !(baked && grouped && p.terrace >= 0))
                queue.push_back({r2, horizontal, i, p.lot});
        }
        std::sort(queue.begin(), queue.end(), [](Target a, Target b) {
            if (a.range2 != b.range2)
                return a.range2 < b.range2;
            return a.panel == b.panel ? a.lot < b.lot : a.panel < b.panel;
        });
    }
};

FacadeDetails::FacadeDetails() : cache(std::make_unique<Cache>()) {
}
FacadeDetails::~FacadeDetails() = default;

void FacadeDetails::setBay(const District& d) {
    cache->district.assign(d);
    cache->invalidateBay();
}
void FacadeDetails::setBayRoads(std::span<const uint8_t> bc5, uint32_t side) {
    cache->district.streets.assign(bc5, side);
    cache->invalidateBay();
}
const bay::RoadMap& FacadeDetails::bayRoads() const {
    return cache->district.streets;
}
void FacadeDetails::sampleBay(const Frame& f, Terrain terrain, std::vector<FacadePart>& out) {
    out.clear();
    auto& c = *cache;
    if (f.site.w != 1 || f.viewport.y <= 0 || f.upTan.w <= 0 ||
        terrain.bay.size() != resolution * resolution || f.eye.y > 1000 || c.district.groups.empty() ||
        c.district.streets.empty())
        return;
    c.distantTerrace(f, terrain, out);
    if (f.eye.y - bayGround(terrain, {f.site.x, f.site.y}) > 570.f)
        return;
    if (!c.baked || squared(c.anchor - Point{f.site.x, f.site.y}) > square(refresh))
        c.buildBay(f);
    c.emit({}, nullptr, f, terrain, f.eye.y, out);
}

void FacadeDetails::sample(const CityStream& stream, const CityMap& map, const Frame& f, Terrain terrain,
                           std::vector<FacadePart>& out) {
    sample(stream.entries(), map, f, terrain, out);
}

void FacadeDetails::sample(std::span<const CityEntry> entries, const CityMap& map, const Frame& f,
                           Terrain terrain, std::vector<FacadePart>& out) {
    out.clear();
    if (f.site.w != 4 || f.viewport.y <= 0 || f.upTan.w <= 0 || f.eye.y > maxRelief + 1450)
        return;
    float eye = f.eye.y - float(terrain.surface(geographic(f.camera)));
    if (eye > 1450)
        return;
    Pages wanted{};
    bool any = false;
    for (uint32_t slot = 0; slot < std::min(entries.size(), size_t(citySlots)); ++slot) {
        auto tr = map.transform[slot];
        auto count = map.counts[slot];
        const auto& page = entries[slot];
        if (tr.w <= 0 || tr.z <= 0 || !page.tile || page.key.z != cityZoom ||
            count[0] != uint32_t(page.key.x) || count[1] != uint32_t(page.key.y))
            continue;
        auto& t = *page.tile;
        float bound = float(t.span * .54) + extentM + 48;
        if (std::abs(tr.x - f.site.x) > bound || std::abs(tr.y - f.site.y) > bound || t.span <= 0)
            continue;
        wanted[slot] = {page.key,
                        reinterpret_cast<uintptr_t>(page.tile.get()),
                        std::min(count[2], uint32_t(t.buildings.size())),
                        tr.x,
                        tr.y,
                        tr.z};
        any = true;
    }
    if (!any)
        return;
    auto& c = *cache;
    if (c.baked || c.pages != wanted || c.parallel != f.site.z ||
        squared(c.anchor - Point{f.site.x, f.site.y}) > square(refresh))
        c.build(entries, map, f, wanted);
    c.emit(entries, &map, f, terrain, eye, out);
}

void FacadeDetails::Cache::emit(std::span<const CityEntry> entries, const CityMap* map, const Frame& f,
                                Terrain terrain, float eye, std::vector<FacadePart>& out) {
    if (full)
        return;
    out.reserve(maxFacadeDetails);
    gather(map, f, eye, terrain);
    float scale = std::clamp(f.viewport.y / (1800 * f.upTan.w), .76f, 1.27f);
    for (auto q : queue) {
        auto& lot = lots[q.lot];
        const auto& b = lot.building;
        auto before = out.size();
        Parts m{out, {b.center.x, b.center.z}, {b.axes.x, b.axes.y}, lot.parent, b.seed};
        Layout grid(b);
        if (q.panel == noPanel) {
            auto& tile = *entries[lot.parent / maxVectorBuildings].tile;
            auto ring = std::span(tile.points).subspan(b.first, b.count);
            if ((b.paint & 0x30000000u) && !(grid.gable && b.equipment.z > 1.7f))
                chimney(m, b, grid, ring, lot.area.style == Britain);
            roofTrim(m, b, ring, q.range2 < square(79 * scale));
        } else {
            auto p = panels[q.panel].fitted(grid.bay);
            m.start = p.start;
            m.t = p.tangent;
            m.seed = p.seed;
            m.inset = p.inset;
            uint32_t trim =
                grid.glass          ? 0x879397
                : lot.area.bayHouse ? 0xe1daca
                : lot.area.style == Britain && grid.home && architecture::wallOf(b) == architecture::Brick
                    ? 0xb6a593
                : lot.area.style == Britain                    ? pale
                : lot.area.style == Paris                      ? 0xd4c8b4
                : lot.area.style == NewYork && b.center.y < 32 ? 0xb7ac9b
                : lot.area.style == Italy                      ? 0xb8ab94
                : lot.area.style == NorthAmerica && grid.home  ? 0xcdc9bb
                                                               : b.paint & 0xffffffu;
            uint32_t frame = grid.glass                  ? 0x515e65
                             : lot.area.chalet           ? (b.seed & 8u ? 0x60402c : 0x714d37)
                             : lot.area.bayHouse         ? 0x6d7067
                             : lot.area.style == Paris   ? 0xb7aa98
                             : lot.area.style == Britain ? 0xb2a591
                             : lot.area.style == NorthAmerica && grid.home ? 0xbeb9ab
                                                                           : 0x585453;
            Front front{m,
                        p,
                        b,
                        lot.area,
                        grid,
                        q.horizontal2,
                        eye - b.floor,
                        scale * (.91f + .18f * fraction(p.seed)),
                        trim,
                        frame};
            if (baked)
                sanFrancisco(front, terrain);
            else {
                if (front.p.street)
                    front.onPavement(*entries[lot.parent / maxVectorBuildings].tile, terrain);
                front.build(false);
            }
        }
        if (m.overflow) {
            out.resize(before);
            break;
        } // never submit a detached partial assembly
    }
}
} // namespace frog
