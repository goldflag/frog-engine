#include "picking.hpp"
#include "regions.hpp"
#include "tiles.hpp"
#include "vector_internal.hpp"
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace frog;
using namespace frog::architecture;
using namespace frog::vector_tile;
constexpr Geo paris{48.859, 2.329}, london{51.51, -.141}, ny{40.749, -73.982};
constexpr Geo milan{45.464, 9.184}, tokyo{35.659, 139.748}, bay{37.781, -122.438};

void check(bool pass, const char* why) {
    if (!pass)
        throw std::runtime_error(why);
}

void families() {
    check(locate(paris).region == Paris && locate(london).region == Britain &&
              locate(milan).region == Italy && locate(tokyo).region == Japan &&
              locate(ny).region == NewYork && locate(bay).region == California,
          "Starter cities");
    check(locate({59.33, 18.07}).region == Nordic && locate({25.2, 55.27}).region == Desert &&
              locate({1.28, 103.85}).region == Tropical && locate({37.56, 126.98}).region == EastAsia &&
              locate({52.5, 13.4}).region == Continental && locate({46.62, 8.04}).region == Alpine,
          "Wider geographic coverage");
    int zinc = 0, clay = 0, brick = 0, curtain = 0, pitched = 0;
    for (unsigned j = 0; j < 256; ++j) {
        auto make = [&](Geo at, float h, float size) {
            Material m = material(locate(at), recipe(j), size, h, true);
            Building b{};
            b.paint = m.paint;
            b.equipment.w = float(m.code);
            check(regionOf(b) == locate(at).region && wallOf(b) != Unspecified, "Material packing");
            return b;
        };
        auto stone = make(paris, 20, 378);
        check((stone.paint & 0x10000000u) || wallOf(stone) == Glazing, "Historic Paris detailed frontage");
        zinc += roofOf(stone) == Zinc;
        clay += roofOf(make(milan, 18, 650)) == Clay;
        brick += wallOf(make(london, 15, 230)) == Brick;
        curtain += wallOf(make(ny, 138, 800)) == Glazing;
        pitched += bool(make(tokyo, 8, 130).paint & 0x08000000u);
    }
    for (int count : {zinc, clay, brick, curtain, pitched})
        check(count > 110 && count < 254, "Regional preferences need both coherence and variation");

    auto stock = [](Geo g, Wall finish) {
        int total = 0;
        for (unsigned i = 0; i < 256; ++i) {
            auto m = material(locate(g), recipe(i), 580, 16.f, false);
            total += ((m.code >> 4u) & 7u) == finish;
        }
        return total;
    };
    Geo islington{51.542, -.108};
    check(stock(london, Limestone) > stock(islington, Limestone) + 75 &&
              stock(london, Brick) + 75 < stock(islington, Brick),
          "West End masonry and Islington terraces need distinct preferences");
    check(!wideBay(Italy, Stucco, 2064u, 17.f) && wideBay(Italy, Metal, 2064u, 17.f),
          "A historic apartment and a metal office should not always have the same frontage");

    // A generalized block uses its geographic identity at decode and at
    // GPU upload. Neither the batch index nor the camera enters the style.
    Float4 p{16, -10, 1, 0}, size{11, 13, 19, 0};
    auto at = blockSite(paris, 4147, 2817, p, 3200.);
    auto far = at.appearance(size);
    auto near = material(locate(paris), at.seed, 4 * size.x * size.y, size.z, false);
    check(near.paint == far.paint && near.code == far.code, "Generalized and detailed blocks disagree");
}

TileKey key(Geo at) {
    auto q = mercator(at, 14);
    return {14, int(q.x), int(q.y)};
}

void validate(const VectorTile& tile, const Building& b) {
    uint32_t code = uint32_t(b.equipment.w);
    auto section = Roofline::unpack(code);
    uint32_t roof = gabled(b) ? HouseRoof::unpack(code).packed() : section.packed();
    check(code == ((code & 1023u) | roof) && code < 1u << 24, "Inexact GPU roof word");
    unsigned extra = (b.paint & satellitePlant) ? plantGroups(b.count) * plantVertices : 0;
    check(b.bin < farTree &&
              (b.bin == 1 ? 42 : shapes[b.bin] * 9 - 6) >= roofVertices(b.count, section, gabled(b)) + extra,
          "Roof strips exceed draw");
    if (extra) {
        bool shaft = (b.paint & 0x30000000u) || roofOf(b) == Clay;
        check((section.profile == Flat || (shaft && section.profile != Setback)) && b.equipment.z > 1.7f &&
                  b.base < 0,
              "Unanchored service group");
    }
    check(b.center.y > roofRise(b), "Roof obscures entire wall");
    if (section.profile == Flat)
        return;
    check(section.run > 0 && section.rise > 0 && b.count <= maxRoofEdges && b.base < 0, "Unsafe roof");
    auto first = tile.points.data() + b.first;
    Point cap[maxRoofEdges];
    bool joined = b.paint & joinedWall;
    unsigned cuts = 0;
    for (unsigned j = 0; j < b.count; ++j) {
        auto n = neighbours(first, b.count, j, joined);
        cap[j] = inset(first[n.previous], first[j], first[n.next], section.run);
        cuts += n.next != (j + 1) % b.count;
        for (unsigned i = 0; i < j; ++i)
            if (first[j].x == first[i].x && first[j].z == first[i].z)
                check(cap[i].x == cap[j].x && cap[i].z == cap[j].z, "Open seam on a joined roof");
    }
    if (joined)
        check(cuts == 2, "Synthetic bridge should leave no slope across a courtyard");
    for (unsigned k = 0; k < 3 * (b.count - 2); k += 3) {
        auto t = tile.triangles.data() + b.roof + k;
        auto orientation = [&](const Point* edge) {
            auto a = edge[t[0]], p = edge[t[1]], q = edge[t[2]];
            return (p.x - a.x) * (q.z - a.z) - (p.z - a.z) * (q.x - a.x);
        };
        check(orientation(first) > 0 && orientation(cap) > 0, "Inverted cap or footprint");
    }
}

void surfaces(Geo at, float h, Profile expected) {
    TileBuilder builder(key(at));
    auto& tile = builder.out;
    Attributes attrs{};
    attrs.height = h;
    attrs.color = "#1b3456";
    // Several translations exercise different recipes without hard-coding
    // which source identifier happens to get a setback.
    for (unsigned i = 0; i < 24; ++i) {
        double x = 251 + i;
        tile.buildings.clear();
        tile.identities.clear();
        builder.building(attrs, {{{x, 253}, {x + 10, 253}, {x + 10, 259}, {x, 259}}, {4}});
        check(tile.buildings.size() == 1, "Missing rectangular footprint");
        const auto& b = tile.buildings.front();
        validate(tile, b);
        check(b.center.y == h && (b.paint & 0xffffffu) == 0x1b3456, "Source height or pigment overwritten");
        auto section = Roofline::unpack(uint32_t(b.equipment.w));
        if (section.profile != expected)
            continue;
        auto axes = tangent(tile.origin);
        auto hit = [&](float z) {
            Vec3 eye = axes.up * (radius + 300) + axes.east * b.center.x + axes.south * z;
            auto result = pickVectorTile(tile, {}, eye, axes.up * -1.);
            check(result && result->feature == tile.identities.front(), "Missed roof pick");
            return 300. - result->distance;
        };
        float edge = tile.points[b.first].z;
        check(std::abs(hit(b.center.z) - h) < .01, "Picker disagrees with cap");
        for (float t : {.1f, .45f, .85f}) {
            float gain = expected == Setback ? 0.f : t;
            if (expected == Mansard) {
                float knee = section.knee();
                gain = t < knee ? Roofline::lowerPitch * t / knee
                                : std::lerp(Roofline::lowerPitch, 1.f, (t - knee) / (1.f - knee));
            }
            check(std::abs(hit(edge + t * section.run) - h + (1.f - gain) * section.rise) < .01,
                  "Picker disagrees with eave pitch");
        }
        return;
    }
    throw std::runtime_error("Expected a regional roof profile");
}

void irregular() {
    TileBuilder b(key(paris));
    Attributes attrs{};
    attrs.height = 22.5f;
    Polygon court{
        {{240, 242}, {270, 242}, {270, 263}, {240, 263}, {249, 249}, {249, 257}, {259, 257}, {259, 249}},
        {4, 8}};
    Polygon notch{{{229, 240},
                   {242, 240},
                   {242, 246},
                   {243, 246},
                   {243, 252},
                   {236, 252},
                   {236, 248},
                   {234, 248},
                   {234, 252},
                   {229, 252}},
                  {10}};
    unsigned slopedCourts = 0, slopedReturns = 0, groups = 0;
    for (int i = 0; i < 12; ++i) {
        for (auto* poly : {&court, &notch}) {
            for (auto& p : poly->vertices)
                p.y += .875;
            b.building(attrs, *poly);
            auto& building = b.out.buildings.back();
            validate(b.out, building);
            groups += (building.paint & satellitePlant) != 0;
            if (roofRise(building) > 0)
                ++(poly == &court ? slopedCourts : slopedReturns);
        }
    }
    check(slopedCourts > 6 && slopedReturns > 6, "No usable insets on courts or concave wings");
    check(groups > 0, "No additional plant on large joined roofs");
    attrs.minimum = 9.f;
    b.building(attrs, court);
    const auto& high = b.out.buildings.back();
    check(high.base == attrs.minimum && high.center.y == attrs.height && !roofRise(high) && !high.equipment.z,
          "Raised parts must stay at their supplied heights");
}

void houses() {
    // A measured red house terminates an estimated terrace. The long
    // shared edges run into the block, so the ridge runs across them.
    TileBuilder row(key({51.533, -.109}));
    for (unsigned i = 0; i < 16; ++i) {
        Attributes a{};
        a.height = i == 0 ? 11.86f : 5.f;
        a.estimate = i != 0;
        if (i == 0)
            a.color = "#813323";
        double x = 234. + i * 2;
        row.building(a, {{{x, 255}, {x + 2, 255}, {x + 2, 259}, {x, 259}}, {4}});
    }
    row.trimBuildings();
    row.terraces();
    auto& plots = row.out.buildings;
    check(plots.size() == 16, "Terrace merged separate addresses");
    check(plots[0].center.y == 11.86f && (plots[0].paint & 0xffffffu) == 0x813323,
          "Terrace fitting overrode a mapped colour or height");
    int joined = 0;
    for (unsigned i = 1; i < plots.size(); ++i) {
        auto& b = plots[i];
        validate(row.out, b);
        if (!gabled(b))
            continue;
        check(std::abs(b.axes.x) > .99f && b.axes.z < b.axes.w &&
                  HouseRoof::unpack(uint32_t(b.equipment.w)).hip == 0.f,
              "A narrow terrace received an end-on ridge or hip");
        if (i > 1 && gabled(plots[i - 1])) {
            auto& prior = plots[i - 1];
            check(b.center.y == prior.center.y && roofRise(b) == roofRise(prior) &&
                      roofOf(b) == roofOf(prior),
                  "Shared party wall changed the inferred eave, slope or material");
            ++joined;
        }
    }
    check(joined > 7, "No coherent run of inferred terrace roofs");

    // Four pitched faces retain the existing six-triangle cap. The
    // maximum height is the supplied ridge and picking must follow the
    // two short end slopes as well as the main front and back slopes.
    TileBuilder sample(key({35.655, 139.659}));
    auto& tile = sample.out;
    for (int i = 0; i < 32; ++i) {
        Attributes a{};
        a.height = 9.25f;
        double x = 242. + .75 * i;
        tile.buildings.clear();
        tile.identities.clear();
        sample.confidence.clear();
        sample.building(a, {{{x, 252}, {x + 3.5, 252}, {x + 3.5, 254}, {x, 254}}, {4}});
        check(tile.buildings.size() == 1, "Detached house missing");
        auto& b = tile.buildings.front();
        validate(tile, b);
        auto roof = HouseRoof::unpack(uint32_t(b.equipment.w));
        if (!gabled(b) || !roof.hip)
            continue;
        check(b.center.y == a.height && b.equipment.z > 1.7f && roof.rise > 0 && roof.hip < .5f &&
                  roofVertices(b.count, {}, true) == 42,
              "Hipped roof changed the mapped height or draw size");
        auto basis = tangent(tile.origin);
        auto height = [&](float dx, float dz) {
            Vec3 eye =
                basis.up * (radius + 120.) + basis.east * (b.center.x + dx) + basis.south * (b.center.z + dz);
            auto p = pickVectorTile(tile, {}, eye, basis.up * -1.);
            check(bool(p), "Missing hip intersection");
            return 120. - p->distance;
        };
        check(std::abs(height(0, 0) - a.height) < .01, "Lowered centre ridge");
        for (float side : {-1.f, 1.f}) {
            float target = a.height - .5f * roof.rise;
            check(std::abs(height(side * b.axes.z * (1.f - roof.hip), 0) - target) < .01 &&
                      std::abs(height(0, side * b.axes.w * .5f) - target) < .01,
                  "Hipped roof picker disagrees");
        }
        return;
    }
    throw std::runtime_error("Expected a fitted hipped roof");
}

void irregularGables() {
    TileBuilder builder(key({46.624, 8.04}));
    auto& tile = builder.out;
    Attributes attrs{};
    attrs.height = 11.f;
    Polygon porch{{{250, 250}, {256, 250}, {256, 253}, {254, 253}, {254, 255}, {250, 255}}, {6}};
    for (int i = 0; i < 12; ++i) {
        tile.buildings.clear();
        tile.identities.clear();
        for (auto& p : porch.vertices)
            p.x += .25;
        builder.building(attrs, porch);
        check(tile.buildings.size() == 1, "Porch return lost in roof fitting");
        auto& b = tile.buildings.front();
        if (!gabled(b))
            continue;
        validate(tile, b);
        check(b.base < -4 && b.count == 6 && b.center.y == attrs.height && !b.equipment.z,
              "Irregular gable lost its mapped height, six corners or downhill footing");
        auto basis = tangent(tile.origin);
        float x = tile.points[b.first].x + 3.f;
        for (float t : {-.79f, -.29f, .0f, .37f, .78f}) {
            Vec3 eye = basis.up * (radius + 100) + basis.east * x + basis.south * (b.center.z + t * b.axes.w);
            auto pick = pickVectorTile(tile, {}, eye, basis.up * -1.);
            check(pick && std::abs(100. - pick->distance - attrs.height + roofRise(b) * std::abs(t)) < .01,
                  "Gable ray missed the ridge or one of its pitches");
        }
        attrs.minimum = 3.2f;
        builder.building(attrs, porch);
        check(tile.buildings.back().base == attrs.minimum && !gabled(tile.buildings.back()),
              "A raised Alpine part must preserve the supplied clearance");
        TileBuilder inferred(key({46.624, 8.04}));
        attrs.minimum = 0.f;
        attrs.estimate = true;
        inferred.building(attrs, porch);
        auto& estimate = inferred.out.buildings.front();
        check(gabled(estimate) && estimate.center.y - roofRise(estimate) > 5.5f,
              "An estimated chalet needs living space below the attic");
        return;
    }
    throw std::runtime_error("Expected an irregular chalet gable");
}
} // namespace

int main() {
    try {
        families();
        surfaces(paris, 22.5f, Sloping);
        surfaces(paris, 22.5f, Mansard);
        surfaces(ny, 83, Setback);
        irregular();
        irregularGables();
        houses();
        std::puts("Regional palettes, elevation limits, joined roofs, draw bins and picking passed");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
