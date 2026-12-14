#pragma once
#include "district.hpp"
#include <algorithm>
#include <cmath>

namespace frog::architecture {
// Hints for missing attributes, not administrative boundaries. The same
// neighbourhood lookup serves generalized blocks and individual footprints.
enum Region : uint32_t {
    General,
    Paris,
    Britain,
    NewYork,
    Japan,
    Italy,
    California,
    Mediterranean,
    Continental,
    Nordic,
    Desert,
    Tropical,
    EastAsia,
    NorthAmerica,
    Alpine
};
struct Location {
    Region region;
    float urban{}, business{};
    // A soft preference for local period stock. A central neighbourhood
    // and its post-war fringe can share a city but have different walls.
    float traditional{.5f};
};
inline Location locate(Geo at) {
    const double y = at.lat, x = at.lon;
    auto box = [=](double s, double n, double w, double e) { return y >= s && y < n && x >= w && x < e; };
    auto core = [=](double lat, double lon, double dy, double dx) {
        double v = (y - lat) / dy, u = (x - lon) / dx;
        return float(std::clamp(1.45 - 1.45 * (v * v + u * u), 0., 1.));
    };
    if (box(48.60, 49.10, 1.95, 2.76))
        return {Paris, core(48.86, 2.344, .122, .186), core(48.89, 2.238, .016, .024),
                core(48.861, 2.341, .056, .079)};
    if (box(49.8, 59.9, -10.7, 1.9) && (y > 51.3 || x > -5.9))
        return {Britain, core(51.511, -.122, .064, .127),
                std::max({core(51.514, -.087, .013, .030), core(51.504, -.018, .009, .018),
                          .53f * core(51.505, -.094, .008, .03)}),
                std::max(core(51.512, -.138, .021, .036), .8f * core(51.501, -.181, .014, .037))};
    if (box(40.46, 41.03, -74.31, -73.65))
        return {NewYork, std::max(core(40.744, -73.988, .088, .068), .70f * core(40.685, -73.98, .09, .11)),
                std::max({core(40.755, -73.98, .027, .021), core(40.71, -74.01, .014, .014),
                          .64f * core(40.745, -73.935, .011, .012)}),
                std::max({core(40.725, -73.998, .019, .031), core(40.685, -73.976, .043, .04),
                          .78f * core(40.786, -73.965, .034, .028)})};
    if (box(30, 45.6, 129.4, 145.9) && (y < 34.5 || x > 131.8) && (y < 40 || x > 138))
        return {Japan, std::max(core(35.685, 139.737, .112, .155), core(34.69, 135.5, .048, .046)),
                std::max({core(35.691, 139.694, .018, .015), core(35.679, 139.766, .028, .020),
                          .66f * core(35.66, 139.735, .022, .044), .81f * core(34.70, 135.5, .013, .016)}),
                std::max(core(35.724, 139.791, .034, .045), .83f * core(35.009, 135.762, .051, .056))};
    if (box(46.18, 46.94, 6.90, 9.16) || box(46.33, 47.45, 9.16, 12.98))
        return {Alpine};
    if (box(44, 46.3, 7.4, 13.8) || box(41, 44, 10.1, 15.9) || box(36.5, 41, 12.3, 18.6))
        return {Italy,
                std::max({core(45.47, 9.188, .080, .112), core(41.9, 12.493, .055, .078),
                          .78f * core(43.772, 11.255, .041, .053), .8f * core(44.495, 11.344, .029, .036)}),
                std::max(core(45.485, 9.191, .011, .013), core(45.479, 9.155, .010, .013)),
                std::max({core(45.465, 9.189, .024, .039), core(41.897, 12.482, .029, .035),
                          core(43.772, 11.255, .015, .023), core(44.495, 11.344, .014, .02)})};
    if (box(32.3, 42.2, -125, -116))
        return {California, core(37.779, -122.423, .059, .085), core(37.79, -122.399, .015, .021),
                core(37.774, -122.438, .031, .039)};
    if (box(35, 71, -10.7, 40))
        return {y < 44 ? Mediterranean : y > 55 ? Nordic : Continental};
    if (box(19, 38, -17, 69))
        return {Desert};
    if (box(21, 48, 104, 146))
        return {EastAsia};
    if (box(26, 72, -169, -53))
        return {NorthAmerica, std::max(core(41.886, -87.63, .044, .036), core(42.356, -71.063, .043, .065)),
                std::max(core(41.886, -87.63, .026, .021), core(42.357, -71.055, .017, .021)),
                box(40.9, 47.5, -73.7, -66.) ? .94f : .38f};
    if (std::abs(y) < 23.5)
        return {Tropical};
    return {General};
}

enum Wall : uint32_t { Unspecified, Limestone, Brick, Stucco, Concrete, Siding, Metal, Glazing };
enum Roof : uint32_t { Membrane, Zinc, Slate, Clay, Ceramic, Sheet, Pale, Gravel };
enum Profile : uint32_t { Flat, Sloping, Setback, Mansard };
enum Curtain : uint32_t { Unitized, Ribbon, Fins, Bronze, Framed };

// Keep the physical bays and their surface treatment in sync with
// architecture.glsl and building_walls.glsl.
inline Curtain curtainType(Region city, uint32_t seed) {
    Curtain model = Curtain((seed >> 20u) % 5u);
    if (city == Japan && model == Bronze && (seed & 4u))
        return Ribbon;
    if (city == NewYork && model == Ribbon && (seed & 4u))
        return Bronze;
    return model;
}
inline bool wideBay(Region city, Wall finish, uint32_t seed, float height) {
    if (!(seed & 2048u))
        return false;
    bool narrow = (city == Italy && finish != Concrete && finish != Metal && height < 35.f) ||
                  (finish == Brick && (city == Britain || city == NewYork) && height < 31.f);
    return !narrow || ((seed >> 4u) & 3u) == 0;
}

// Building::equipment.w is a numeric float, exact for 24 bits. Its bottom
// 12 bits identify the materials and section. On a pitched or stepped roof
// the rest hold run and rise. Flat surveyed walls use those spare bits for
// the construction period and the common height of the entire building.
// Keep the layout in sync with architecture.glsl and city.vert.
struct Roofline {
    Profile profile{};
    float run{}, rise{};
    unsigned strips() const { return profile == Mansard ? 2 : unsigned(profile); }
    // Both pitches meet on the same interpolated contour. The lower
    // pitch takes most of the attic height in a little over a metre.
    float knee() const { return std::clamp(1.06f / run, .16f, .46f); }
    static constexpr float lowerPitch = .71f;
    uint32_t packed() const {
        return (uint32_t(profile) << 10) | (uint32_t(std::round(run * 8)) << 12) |
               (uint32_t(std::round(rise * 4)) << 18);
    }
    static Roofline unpack(uint32_t code) {
        auto profile = Profile((code >> 10) & 3u);
        if (profile == Flat)
            return {};
        return {profile, ((code >> 12) & 63u) * .125f, (code >> 18) * .25f};
    }
};
struct SurveyWall {
    unsigned period{};
    float height{};
    // The input has six periods. Reserve the seventh in memory for an
    // interwar shaft with projecting piers, four open-bottom boxes per edge.
    bool pilasters{};
    static constexpr unsigned pierVertices = 4 * 30;
    static constexpr unsigned maxPierEdges = 16;
    static_assert((9 + pierVertices) * maxPierEdges <= shapes[farTree - 1] * 9);
    uint32_t packed() const {
        unsigned kind = pilasters ? 7u : period;
        return (kind << 12) | (uint32_t(std::clamp(std::round(height), 0.f, 511.f)) << 15);
    }
    static SurveyWall unpack(uint32_t code) {
        if ((code & 15u) != NewYork || ((code >> 10) & 3u) != Flat)
            return {};
        unsigned kind = (code >> 12) & 7u;
        return {kind == 7u ? 3u : kind, float(code >> 15), kind == 7u};
    }
};
inline Region regionOf(const Building& b) {
    return Region(uint32_t(b.equipment.w) & 15u);
}
inline Wall wallOf(const Building& b) {
    return Wall((uint32_t(b.equipment.w) >> 4) & 7u);
}
inline Roof roofOf(const Building& b) {
    return Roof((uint32_t(b.equipment.w) >> 7) & 7u);
}
// Four-corner gables use the small existing template. Both paged and
// surveyed Bay houses reserve larger draws to clip irregular footprints.
inline bool gabled(const Building& b) {
    return (b.paint & 0x08000000u) && ((b.count == 4 && b.axes.w < 10) || (b.equipment.w > 0 && b.count > 4));
}
// On low pitched houses the unused contour bits encode the vertical
// rise in eighths of a metre and the fraction of the ridge removed at
// each end by a hip. Four pitches cost the same six triangles as a gable.
// A zero high word keeps the original gable used by the survey charts.
struct HouseRoof {
    float rise{}, hip{};
    uint32_t packed() const {
        unsigned height = unsigned(std::clamp(std::round(8.f * rise), 0.f, 63.f));
        unsigned cut = unsigned(std::clamp(std::round(128.f * hip), 0.f, 63.f));
        return (height << 18) | (cut << 12);
    }
    static HouseRoof unpack(uint32_t code) {
        return {float(code >> 18u) * .125f, float((code >> 12u) & 63u) / 128.f};
    }
};
inline float roofRise(const Building& b) {
    if (gabled(b)) {
        float rise = HouseRoof::unpack(uint32_t(b.equipment.w)).rise;
        return rise > 0 ? rise : std::min(3.f, b.axes.w * .42f);
    }
    return Roofline::unpack(uint32_t(b.equipment.w)).rise;
}

// Per corner, an irregular gable needs six wall vertices and at most
// nine for its raking end. Each ear may split into three triangles.
inline unsigned roofVertices(unsigned n, Roofline section, bool gable) {
    if (gable)
        return n == 4 ? 42 : 15 * n + 9 * (n - 2);
    return n * (9 + 6 * section.strips()) - 6;
}

inline constexpr uint32_t joinedWall = 1u << 30;
// Paged buildings only. The baked Bay chart uses the same bit for retail.
inline constexpr uint32_t satellitePlant = 1u << 31;
inline unsigned plantGroups(unsigned n) {
    return n < 14 ? 1 : n < 26 ? 2 : 3;
}
inline constexpr unsigned plantVertices = 90;
inline constexpr uint32_t maxRoofEdges = 80;
struct Neighbours {
    uint32_t previous, next;
};
// The artificial bridge across a courtyard is traversed in both directions.
// At a doubled endpoint follow the continuation of the real wall. Keeping
// both copies at exactly the same inset prevents a slit across the roof.
inline Neighbours neighbours(const Point* loop, uint32_t n, uint32_t i, bool joined) {
    Neighbours edge{(i + n - 1) % n, (i + 1) % n};
    if (!joined)
        return edge;
    auto same = [=](uint32_t a, uint32_t b) { return loop[a].x == loop[b].x && loop[a].z == loop[b].z; };
    for (uint32_t k = 0; k < n; ++k) {
        if (k == i || !same(i, k))
            continue;
        uint32_t previous = (k + n - 1) % n, next = (k + 1) % n;
        if (same(edge.next, previous))
            edge.next = next;
        if (same(edge.previous, next))
            edge.previous = previous;
    }
    return edge;
}
// Intersect the two offset edge lines. Limit the mitre at sharp corners
// and tiny returns. The decoder also tests the whole resulting cap for
// inversions before accepting this profile. Mirrored in city.vert.
inline Point inset(Point a, Point p, Point c, float run) {
    float ux = p.x - a.x, uz = p.z - a.z, vx = c.x - p.x, vz = c.z - p.z;
    float u = std::max(.001f, std::sqrt(ux * ux + uz * uz));
    float v = std::max(.001f, std::sqrt(vx * vx + vz * vz));
    ux /= u;
    uz /= u;
    vx /= v;
    vz /= v;
    float limit = .46f * std::min(u, v) / std::max(.001f, std::abs(ux * vz - uz * vx));
    float k = std::min(limit, run / std::max(.20f, 1.f + ux * vx + uz * vz));
    return {p.x - k * (uz + vz), p.z + k * (ux + vx)};
}

struct Material {
    uint32_t paint, code;
};
struct Sample {
    uint32_t color;
    Wall wall;
};

// sRGB reflectance swatches. Vary the wall construction together with
// its colour. A buff stock brick, for example, still takes brick relief.
inline Sample swatch(Region region, unsigned index) {
    constexpr Sample paris[]{{0xd1c5ad, Limestone}, {0xbdb39e, Limestone}, {0xd6cebc, Stucco},
                             {0xc9bba5, Limestone}, {0xb1a590, Limestone}, {0xe0d6bc, Limestone},
                             {0xa49b8f, Stucco},    {0xc4bcb0, Limestone}};
    constexpr Sample london[]{{0x968266, Brick},     {0xb3a07c, Brick},    {0xd1c6ae, Limestone},
                              {0x986e58, Brick},     {0xb8afa2, Concrete}, {0xc6af86, Brick},
                              {0xd9cfb8, Limestone}, {0x988672, Brick}};
    constexpr Sample york[]{{0x876451, Brick}, {0x918073, Brick}, {0x826455, Brick}, {0xb3a693, Limestone},
                            {0x785b50, Brick}, {0x9f856d, Brick}, {0x8a7766, Brick}, {0xbfb4a1, Limestone}};
    constexpr Sample japan[]{{0xb1afaa, Concrete}, {0xd2d0c8, Stucco},   {0x959694, Concrete},
                             {0x7d7c77, Metal},    {0xc4bbab, Concrete}, {0xab9587, Brick},
                             {0xbfc3c3, Metal},    {0xd6d2c7, Concrete}};
    constexpr Sample milan[]{{0xc9b498, Stucco}, {0xd7ccb7, Stucco},    {0xb4a28a, Stucco},
                             {0xcdba96, Stucco}, {0xc7b39e, Limestone}, {0xb59a84, Stucco},
                             {0x9b7463, Brick},  {0xc6bbb0, Concrete}};
    constexpr Sample pacific[]{{0xc3bca9, Siding}, {0xd4d1c7, Stucco}, {0xa6b0ae, Siding},
                               {0xc6a898, Stucco}, {0xb3ac9a, Siding}, {0x94a3a4, Siding},
                               {0xe1dcca, Stucco}, {0xcdb997, Siding}};
    constexpr Sample stucco[]{{0xd7c9ad, Stucco}, {0xc9bca7, Stucco},   {0xc4ab8c, Stucco},
                              {0xb1987c, Stucco}, {0xb0a698, Concrete}, {0xddcebb, Stucco},
                              {0xc4b39c, Stucco}, {0xded8c8, Stucco}};
    constexpr Sample alpine[]{{0x694935, Siding}, {0x835b40, Siding}, {0x564134, Siding}, {0x815f46, Siding},
                              {0x574137, Siding}, {0x946b4d, Siding}, {0xc1b5a0, Stucco}, {0xcac2b4, Stucco}};
    constexpr Sample nordic[]{{0x8d4436, Siding}, {0xb38f5f, Siding}, {0x7d4943, Siding}, {0xaba899, Siding},
                              {0x7b8885, Siding}, {0xb09275, Brick},  {0xc9bca1, Stucco}, {0xd6d0c7, Siding}};
    constexpr Sample modern[]{{0x93999a, Concrete}, {0xb1b3af, Concrete}, {0x817f7a, Metal},
                              {0xafaa9e, Concrete}, {0x868887, Concrete}, {0xc4c2bb, Concrete},
                              {0x6d7173, Metal},    {0xada9a4, Metal}};
    constexpr Sample general[]{{0xc3b8a4, Stucco}, {0xa19281, Brick},   {0xb9b2a9, Concrete},
                               {0x9f7869, Brick},  {0xb3aba1, Stucco},  {0x948a82, Brick},
                               {0xcec9bc, Stucco}, {0xbcb6aa, Concrete}};
    switch (region) {
    case Paris:
        return paris[index];
    case Britain:
        return london[index];
    case NewYork:
        return york[index];
    case Japan:
        return japan[index];
    case Italy:
        return milan[index];
    case California:
        return pacific[index];
    case Desert:
    case Tropical:
    case Mediterranean:
        return stucco[index];
    case Alpine:
        return alpine[index];
    case Nordic:
        return nordic[index];
    case EastAsia:
        return modern[index];
    default:
        return general[index];
    }
}

inline Sample neighbourhood(Location site, uint32_t seed, float height, bool home) {
    // Change the construction mix as well as the pigment. Examples
    // include Portland stone around the West End, deeper red brick on
    // Victorian terraces, and ochre render in the centre of Milan.
    Sample stock = swatch(site.region, (seed >> 14) & 7u);
    unsigned index = (seed >> 21) & 3u;
    float choice = float((seed >> 3) & 255u) / 255.f;
    bool period = choice < .74f * site.traditional;
    switch (site.region) {
    case Britain: {
        constexpr Sample ashlar[]{
            {0xc9bda7, Limestone}, {0xd9d1c0, Limestone}, {0xb9ae9e, Limestone}, {0xa28e78, Brick}};
        constexpr Sample terrace[]{
            {0x875244, Brick}, {0x99604a, Brick}, {0x775e50, Brick}, {0xcfcbc0, Stucco}};
        if (period && !home)
            return ashlar[index];
        if (!period && choice < .37f)
            return terrace[index];
        break;
    }
    case Paris:
        if (choice > .55f + .45f * site.traditional)
            return index == 0 ? Sample{0x986951, Brick} : Sample{0xc1bbb0, index == 2 ? Concrete : Stucco};
        break;
    case Italy: {
        constexpr Sample palazzo[]{
            {0xd3b275, Stucco}, {0xc6b394, Stucco}, {0xb89176, Stucco}, {0xe0ceb2, Limestone}};
        if (period)
            return palazzo[index];
        if (choice > .78f + .22f * site.traditional)
            return swatch(EastAsia, (seed >> 17) & 7u);
        break;
    }
    case NewYork: {
        constexpr Sample brownstone[]{
            {0x765343, Brick}, {0x895343, Brick}, {0xab917a, Limestone}, {0x96684d, Brick}};
        if (period && height < 43.f)
            return brownstone[index];
        if (height > 44 && choice > .34f)
            return swatch(Paris, (seed >> 15) & 7u);
        break;
    }
    case Japan: {
        constexpr Sample flats[]{
            {0x9b8d81, Concrete}, {0xb8a999, Brick}, {0xddd8ca, Stucco}, {0xb3adb0, Concrete}};
        if (home && choice < .57f)
            return flats[index];
        if (period && home && index == 1)
            return {0x725748, Siding};
        break;
    }
    case California:
        if (home && !period && choice < .44f)
            return {index == 0 ? 0xd9d6cbU : index == 1 ? 0xc3a394U : 0xd1c9bbU, Stucco};
        break;
    default:
        break;
    }
    return stock;
}

inline Material material(Location site, uint32_t seed, float area, float h, bool pitch) {
    Region r = site.region;
    bool home = (area < 355 && h < 15.5f) || (r == Alpine && h < 18 && area < 780);
    bool industrial = area > 1450 && h < 13 && (site.traditional < .55f || h < 8.5f || area > 4200);
    // In the old Italian centres a single ring can surround several
    // adjoining houses, their courtyards and outbuildings.
    bool centro = r == Italy && site.traditional > .53f;
    if (centro && area < 9200 && h > 5.5f)
        industrial = false;
    // Independent draws avoid the shortest houses all sharing one colour
    // and the tallest towers always getting the same curtain wall.
    uint32_t roll = recipe(seed);
    float draw = float(roll & 255) / 255.f;
    float modern = std::clamp(.012f * (h - 18.f), 0.f, .82f);
    if (r == Paris || r == Italy)
        modern *= .42f;
    if (r == NewYork)
        modern *= .68f - .28f * site.traditional;
    modern += site.business * std::clamp((h - 12.f) * .024f, 0.f, .42f);
    bool glass = h > 17 && !industrial && draw < std::min(.93f, modern);
    bool contemporary = glass || (h > 29 && (r == Britain || r == Japan || h > 62) && (roll & 256u));
    bool period = !(industrial || contemporary) && h < 39 && site.business < .79f;
    bool paris = r == Paris && period;
    bool london = r == Britain && period && (h < 20 || site.urban > .15f);
    bool north = r == Continental || r == Nordic || r == NorthAmerica;
    bool clay = r == Italy || r == Mediterranean;
    float gables = r == NewYork              ? .05f
                   : paris                   ? .22f
                   : r == Japan              ? .73f
                   : clay || north || london ? .76f
                                             : .29f;
    if (r == Alpine)
        gables = .97f;
    bool gable = pitch && home && h > 5.5f && float((roll >> 16) & 255) < 255 * gables;
    Sample s =
        contemporary || industrial ? swatch(EastAsia, (seed >> 14) & 7u) : neighbourhood(site, seed, h, home);
    if (r == Alpine && !home)
        s = swatch(Continental, (seed >> 14) & 7u);
    if (r == NorthAmerica && home)
        s = swatch(California, (seed >> 14) & 7u);
    if (industrial)
        s.wall = Metal;
    if (glass)
        s.wall = Glazing;
    Roof top = (roll & 0x1000u) ? Membrane : Gravel;
    if (industrial)
        top = (roll & 0x8000u) ? Pale : Sheet;
    else if (paris)
        top = (roll & 0x1800u) ? Zinc : Slate;
    else if (clay && period)
        top = (gable || ((roll >> 10) & 15u) >= (centro        ? 1u
                                                 : area > 1150 ? 7u
                                                               : 4u))
                  ? Clay
              : (roll & 0x4000u) ? Sheet
                                 : Gravel;
    else if (london || (r == Britain && gable))
        top = (roll & 0x1800u) ? Slate : Zinc;
    else if (r == Alpine && home)
        top = (roll & 0x1800u) ? Slate : Clay;
    else if (r == Japan && home)
        top = (roll & 0x0800u) || (site.traditional > .66f && (roll & 0x400u)) ? Ceramic
              : gable && ((roll >> 12) & 7u) == 0                              ? Clay
                                                                               : Sheet;
    else if (gable || (north && home))
        top = (r == Continental && (roll & 0x0800u)) ? Clay : Slate;
    else if (r == Desert || (roll & 0x7000u) == 0)
        top = Pale;
    else if (r == Tropical && home)
        top = Sheet;
    uint32_t flags = (uint32_t(home) << 24) | (uint32_t(industrial) << 25) | (uint32_t(glass) << 26) |
                     (uint32_t(gable) << 27) | (uint32_t(paris) << 28) | (uint32_t(london) << 29);
    return {s.color | flags, uint32_t(r) | (uint32_t(s.wall) << 4) | (uint32_t(top) << 7)};
}
// The z13 decoder and its GPU upload reconstruct the same appearance
// from the same geographic key. SkylineBlock keeps its numeric RGB field.
struct BlockSite {
    Location site;
    uint32_t seed;
    Material appearance(Float4 size) const {
        return material(site, seed, 4.f * size.x * size.y, size.z, false);
    }
};
inline uint32_t blockSeed(int x, int y, Float4 p, double span) {
    uint32_t gx = uint32_t((x + .5 + p.x / span) * 512.);
    uint32_t gy = uint32_t((y + .5 + p.y / span) * 512.);
    uint32_t seed = gx * 0x9e3779b9u ^ gy * 0x85ebca6bu;
    seed ^= seed >> 16;
    seed *= 0x7feb352du;
    return seed ^ (seed >> 15);
}
inline BlockSite blockSite(Geo origin, int x, int y, Float4 p, double span) {
    origin.lat -= p.y / (rad * radius);
    origin.lon += (p.x / span) * (360. / 8192.);
    return {locate(origin), blockSeed(x, y, p, span)};
}
} // namespace frog::architecture
