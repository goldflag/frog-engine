#include "vector_tile.hpp"
#include "night_map.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace {
using namespace frog;
using Bytes = std::vector<uint8_t>;
using XY = std::array<int, 2>;
using Path = std::vector<XY>;
constexpr TileKey equator{14, 8192, 8192};
void check(bool pass, const char* why) {
    if (!pass)
        throw std::runtime_error(why);
}
void reject(const Bytes& data, TileKey key = equator) {
    try {
        (void)decodeVectorTile(key, data);
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error("Bad vector tile accepted");
}

// Tiny writer for wire-level fixtures. No external provider, cache or
// generated data is required in the test suite.
void number(Bytes& b, uint64_t n) {
    while (n >= 128) {
        b.push_back(uint8_t(n | 128));
        n >>= 7;
    }
    b.push_back(uint8_t(n));
}
void field(Bytes& b, unsigned id, uint64_t n) {
    number(b, id * 8);
    number(b, n);
}
void field(Bytes& b, unsigned id, std::span<const uint8_t> data) {
    number(b, id * 8 + 2);
    number(b, data.size());
    b.insert(b.end(), data.begin(), data.end());
}
void field(Bytes& b, unsigned id, std::string_view text) {
    field(b, id, std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(text.data()), text.size()));
}
struct Layer {
    Bytes data;
    int attributeCount{};
    explicit Layer(std::string_view name) {
        field(data, 1, name);
        field(data, 15, 2);
    }
    void attribute(std::string_view name, const Bytes& value) {
        field(data, 3, name);
        field(data, 4, value);
        ++attributeCount;
    }
    void text(std::string_view name, std::string_view s) {
        Bytes v;
        field(v, 1, s);
        attribute(name, v);
    }
    void property(std::string_view name, unsigned type, uint64_t value) {
        Bytes v;
        field(v, type, value);
        attribute(name, v);
    }
    void feature(const Bytes& geometry, bool line = false) {
        Bytes tags, f;
        for (int i = 0; i < attributeCount; i++) {
            number(tags, i);
            number(tags, i);
        }
        field(f, 1, 993);
        field(f, 2, tags);
        field(f, 3, line ? 2 : 3);
        field(f, 4, geometry);
        field(data, 2, f);
    }
    void add(Bytes& b) const { field(b, 3, data); }
    Bytes tile() const {
        Bytes b;
        add(b);
        return b;
    }
};
Path rect(int x, int y, int w, int h) {
    return {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
}
Bytes paths(const std::vector<Path>& list, bool line = false) {
    Bytes result;
    XY prev{};
    for (auto& path : list) {
        for (size_t i = 0; i < path.size(); i++) {
            if (i == 0)
                number(result, 9);
            if (i == 1)
                number(result, 8 * (path.size() - 1) + 2);
            for (int j = 0; j < 2; j++) {
                int d = path[i][j] - prev[j];
                number(result, d < 0 ? -2 * d - 1 : 2 * d);
            }
            prev = path[i];
        }
        if (!line)
            number(result, 15);
    }
    return result;
}

int channel(const VectorTile& t, int x, int y, int c) {
    return t.ground[(y * 512 + x) * 4 + c];
}
double roofArea(const VectorTile& t, const Building& b) {
    double sum = 0;
    for (uint32_t j = 0; j < b.count - 2; j++) {
        auto vertex = [&](unsigned k) {
            auto offset = t.triangles.at(b.roof + j * 3 + k);
            check(offset < b.count, "Roof escapes footprint");
            return t.points.at(b.first + offset);
        };
        auto a = vertex(0), p = vertex(1), q = vertex(2);
        double area = (p.x - a.x) * (q.z - a.z) - (p.z - a.z) * (q.x - a.x);
        check(area >= -.025, "Flipped roof triangle");
        sum += area * .5;
    }
    return sum;
}
void validate(const VectorTile& t) {
    check(t.buildings.size() == t.identities.size(), "Mismatched building keys");
    check(t.buildings.size() <= maxVectorBuildings && t.points.size() <= maxVectorPoints &&
              t.triangles.size() <= maxVectorIndices && t.trees.size() <= maxVectorTrees &&
              t.bridges.size() <= maxBridgeSpans,
          "GPU capacities");
    for (auto& b : t.buildings) {
        check(b.count >= 3 && b.bin > 0 && b.bin < farTree && b.count <= shapes[b.bin], "Building draw bin");
        check(b.center.w > 0 && b.center.y > b.base && b.axes.z > 0 && b.axes.w > 0, "Building extents");
        check(roofArea(t, b) > 0, "Empty roof");
    }
    check(t.ground.size() == 512 * 512 * 4 && t.channels.size() == 512 * 512, "Ground map size");
    check(t.surface.size()==512*512 && t.streets.size()<=maxStreetLines,"Street page size");
    for (uint32_t p:t.surface) check((p&65535u)<=t.streets.size(),"Road pointer outside page");
    for (auto tree : t.trees) {
        check(std::max(std::abs(tree.center.x), std::abs(tree.center.z)) <= t.span * .501,
              "Tree outside tile");
        check((tree.traits & 255u) >= 20 && (tree.traits & 255u) < 128, "Implausible canopy height");
    }
    for (auto deck : t.bridges) {
        for (auto p : {deck.begin, deck.end})
            check(std::abs(p.x) <= t.span * .501 && std::abs(p.z) <= t.span * .501, "Deck outside tile");
        check(deck.flags < 32 && deck.width >= 2 && deck.width <= 55 && deck.layer >= 1 && deck.layer <= 6 &&
                  deck.clearance >= 5 && deck.clearance <= 35,
              "Invalid bridge");
    }
}
void geographicChecks() {
    auto t = decodeVectorTile(equator, {});
    validate(t);
    check(t.origin.lat < 0 && t.origin.lon > 0 && t.span > 2443 && t.span < 2444, "Tile centre near equator");
    check(channel(t, 0, 0, 3) == 128, "Neutral by default");
    auto pole = decodeVectorTile({14, 0, 0}, {});
    check(pole.span > 200 && pole.span < 220 && pole.origin.lat > 85. && pole.origin.lon < -179.9,
          "High latitude projection");
    reject({}, {14, 16384, 0});
    reject({}, {14, 0, -1});
    reject({}, {13, 100, 100});
}
void geometry() {
    Layer block("building");
    block.text("colour", "#1b3456");
    block.property("render_height", 5, 91);
    block.property("render_min_height", 6, 24);
    auto outer = rect(128, 128, 2048, 2048);
    auto court = rect(256, 256, 512, 512), second = rect(1100, 512, 740, 512);
    std::reverse(court.begin(), court.end());
    std::reverse(second.begin(), second.end());
    Path concave{{2304, 128}, {3000, 128}, {3000, 1000}, {2600, 1000}, {2600, 2000}, {2304, 2000}};
    block.feature(paths({outer, court, second, concave}));
    auto t = decodeVectorTile(equator, block.tile());
    validate(t);
    check(t.buildings.size() == 2 && t.identities[0] != t.identities[1], "Independent MultiPolygon keys");
    auto& b = t.buildings[0];
    check(b.center.y == 91 && b.base == 12 && (b.paint & 0xffffff) == 0x1b3456,
          "Wall colour and raised base");
    double m = t.span / 4096.;
    double expected = m * m * (2048 * 2048 - 512 * 512 - 740 * 512);
    check(std::abs(roofArea(t, b) - expected) < 1., "Courtyard coverage");
    check((t.surface[50*512+50]>>16)==0 && (t.surface[50*512+110]>>21)==182,"Courtyard and skyline height");
    check(channel(t, 50, 50, 3) == 128 && channel(t, 110, 50, 3) < 128, "Open courtyard footprint");
    Layer pinched("building");
    Path diamond{{128, 1152}, {384, 1408}, {640, 1152}, {384, 896}};
    pinched.feature(paths({outer, diamond}));
    auto corner = decodeVectorTile(equator, pinched.tile());
    validate(corner);
    check(corner.buildings.size() == 1 &&
              std::abs(roofArea(corner, corner.buildings[0]) - m * m * (2048 * 2048 - 512 * 256)) < 1.,
          "A courtyard touching the wall lost its roof");
    Layer hidden("building");
    hidden.property("hide_3d", 7, 1);
    hidden.feature(paths({outer}));
    check(decodeVectorTile(equator, hidden.tile()).buildings.empty(), "Hidden building outline");
    Layer duplicate("building");
    duplicate.feature(paths({outer, outer}));
    duplicate.property("render_height", 5, 46);
    duplicate.feature(paths({outer}));
    auto unique = decodeVectorTile(equator, duplicate.tile());
    check(unique.buildings.size() == 1 && unique.buildings.front().center.y == 46, "Overlapping copies");
    std::rotate(outer.begin(), outer.begin() + 1, outer.end());
    Layer reorder("building");
    reorder.property("render_min_height", 5, 12);
    reorder.feature(paths({concave, outer, court, second}));
    auto other = decodeVectorTile(equator, reorder.tile());
    check(other.identities.size() == 2 && other.identities[1] == t.identities[0], "Stable building keys");
}
VectorTile buildingAt(TileKey key, Path shape) {
    Layer layer("building");
    layer.feature(paths({shape}));
    return decodeVectorTile(key, layer.tile());
}
void seams() {
    TileKey east{14, equator.x + 1, equator.y};
    auto left = buildingAt(equator, rect(4060, 500, 52, 80));
    auto right = buildingAt(east, rect(-36, 500, 52, 80));
    check(left.buildings.size() == 1 && right.buildings.empty(), "Buffered ownership");
    check(left.points[1].x > left.span * .5, "Buffered outline retained");
    left = buildingAt(equator, rect(3900, 500, 228, 80));
    right = buildingAt(east, rect(-64, 500, 96, 80));
    check(left.buildings.size() == 1 && right.buildings.empty() && left.points[1].x > left.span * .5,
          "Only the complete footprint survives when one neighbour sees a clipped copy");
    left = buildingAt(equator, rect(3996, 600, 164, 80));
    right = buildingAt(east, rect(-64, 600, 164, 80));
    check(left.buildings.size() == 1 && right.buildings.size() == 1, "Large features straddle the seam");
    check(left.buildings[0].center.y == right.buildings[0].center.y &&
              left.buildings[0].paint == right.buildings[0].paint,
          "Shared wall materials and heights");
    auto a = roofArea(left, left.buildings.front()) + roofArea(right, right.buildings.front());
    check(std::abs(a - 200 * 80 * std::pow(left.span / 4096., 2)) < .1, "No seam overlap");
    Layer open("building");
    auto court = rect(3990, 1100, 170, 100);
    std::reverse(court.begin(), court.end());
    open.feature(paths({rect(3900, 1000, 260, 300), court}));
    auto clipped = decodeVectorTile(equator, open.tile());
    validate(clipped);
    check(clipped.buildings.size() == 1, "Apartment block split at its courtyard");
    double expected = (196 * 300 - 106 * 100) * std::pow(clipped.span / 4096., 2);
    check(std::abs(roofArea(clipped, clipped.buildings.front()) - expected) < .1, "Open courtyard coverage");
}
void parkland() {
    Layer park("landcover"),lawn("landcover"),woods("landcover");
    park.text("class","grass");
    park.text("subclass","park");
    park.feature(paths({rect(0,0,4096,4096)}));
    lawn.text("class","grass");
    lawn.text("subclass","grass");
    lawn.feature(paths({rect(0,0,2800,4096)}));
    woods.text("class","wood");
    woods.feature(paths({rect(0,0,800,4096)}));
    Bytes a,b;
    park.add(a); lawn.add(a); woods.add(a);
    woods.add(b); lawn.add(b); park.add(b);
    auto p=decodeVectorTile(equator,a),q=decodeVectorTile(equator,b);
    check(p.ground==q.ground && p.trees.size()==q.trees.size(),"park cover depends on feature order");
    check(channel(p,17,32,2)>222 && channel(p,146,32,2)==188 && channel(p,429,32,2)==192,
          "grass and park layers turned a lawn into woods");
    for(auto& tree:p.trees){
        int x=int(512*(.5+tree.center.x/p.span));
        check(x<100 || x>=350,"tree hiding an open lawn");
    }
}
void surface() {
    Bytes data;
    Layer pitch("landuse");
    pitch.text("class", "pitch");
    pitch.feature(paths({rect(2048, 600, 800, 800)}));
    pitch.add(data);
    Layer airport("aeroway");
    airport.text("class", "runway");
    airport.feature(paths({{{256, 2800}, {2656, 2800}}}, true), true);
    airport.add(data);
    Layer land("landcover");
    land.text("class", "wood");
    land.feature(paths({rect(0, 0, 4096, 4096)}));
    land.add(data);
    Layer lake("water");
    lake.text("class", "lake");
    lake.feature(paths({rect(128, 128, 768, 768)}));
    lake.add(data);
    Layer pond("water");
    pond.text("class", "pond");
    pond.feature(paths({rect(144, 1230, 864, 492)}));
    pond.add(data);
    Layer river("water");
    river.text("class", "river");
    river.feature(paths({rect(2740, 128, 520, 950)}));
    river.add(data);
    Layer road("transportation");
    road.text("class", "primary");
    road.feature(paths({{{0, 2048}, {4096, 2048}}}, true), true);
    road.add(data);
    Layer tunnel("transportation");
    tunnel.text("class", "primary");
    tunnel.text("brunnel", "tunnel");
    tunnel.feature(paths({{{2048, 0}, {2048, 4096}}}, true), true);
    tunnel.add(data);
    Layer building("building");
    building.feature(paths({rect(3000, 3000, 500, 500)}));
    building.add(data);
    auto t = decodeVectorTile(equator, data), replay = decodeVectorTile(equator, data);
    validate(t);
    check(t.ground == replay.ground && t.trees.size() == replay.trees.size() &&
              !std::memcmp(t.trees.data(), replay.trees.data(), t.trees.size() * sizeof(VectorTree)),
          "Non-deterministic page output");
    check(channel(t, 30, 30, 1) == 255 && channel(t, 200, 30, 1) == 0, "Lake coverage");
    check(t.channels == replay.channels && t.channels[30 * 512 + 30] == 0 &&
              t.channels[182 * 512 + 50] == 0 && channel(t, 50, 182, 1) == 255 &&
              t.channels[32 * 512 + 381] == 255, "Channel datum leaked into a forest lake or pond");
    check(t.surface==replay.surface && t.streets==replay.streets,"Non-deterministic street addresses");
    auto line=t.surface[256*512+230]&65535u;
    check(line && line<=t.streets.size() && (t.streets[line-1].traits&4095u)==1280,"Primary width");
    check((t.surface[230*512+256]&65535u)==0,"Tunnel at surface");
    check(channel(t, 230, 256, 0) > 190 && channel(t, 256, 230, 0) == 0, "Road and tunnel separation");
    check(channel(t, 240, 350, 0) > 150, "Runway coverage");
    check(channel(t, 300, 10, 2) > 200 && t.trees.size() > 20000, "Dense forest");

    // Observed empty forest, an unclassified island, then the same
    // peaks with a lake, pitch, road, runway and roof in the way.
    auto peak = [](unsigned x, unsigned y) {
        return 2 * x + (2 * y << 10) + (48u << 20) + (6u << 28);
    };
    std::array observed{peak(300, 10), peak(30, 30), peak(277, 110), peak(230, 256), peak(108, 350),
                        peak(394, 394)};
    std::array<uint8_t, CanopyPage::maskBytes> wood{};
    wood.fill(255);
    auto none = decodeVectorTile(equator, data, {}, {wood, {}});
    check(none.trees.empty(), "Observed empty stand retained inferred crowns");
    auto island = decodeVectorTile(equator, {}, {}, {wood, observed});
    check(channel(island, 50, 50, 2) == 238, "Missing forest floor on unclassified land");
    check(island.trees.size() == observed.size(), "Discarded canopy on unclassified land");
    auto forest = decodeVectorTile(equator, data, {}, {wood, observed});
    check(forest.trees.size() == 1 && (forest.trees[0].traits & 1023u) == 48 &&
              ((forest.trees[0].traits >> 13) & 7u) == 6,
          "Canopy survey changed height or ignored a ground exclusion");
    Layer dwellings("landuse");
    dwellings.text("class", "residential");
    dwellings.feature(paths({rect(0, 0, 4096, 4096)}));
    auto garden = dwellings.tile();
    std::array gardenPeaks{peak(16, 16), peak(400, 36) - (36u << 20)};
    auto inferred = decodeVectorTile(equator, garden);
    auto measured = decodeVectorTile(equator, garden, {}, {wood, gardenPeaks});
    check(inferred.trees.size() > 100 && measured.trees.size() == 1 &&
              (measured.trees[0].traits & 255u) == 48 && channel(measured, 16, 16, 2) == 12,
          "Residential canopy lost height, changed the yard or retained speculative planting");
    TileKey census{14, 4824, 6152};
    auto street = decodeVectorTile(census, garden, {}, {wood, gardenPeaks});
    check(street.trees.size() > 100 && street.trees.size() == decodeVectorTile(census, garden).trees.size(),
          "Canopy observations displaced census plantings");
    size_t lamps = 0;
    for (unsigned i = 3; i < t.ground.size(); i += 4)
        lamps += t.ground[i] > 150;
    check(lamps > 30, "Missing road lights");
    for (auto& tree : t.trees) {
        int x = int(512 * (.5 + tree.center.x / t.span)), y = int(512 * (.5 + tree.center.z / t.span));
        check(channel(t, x, y, 1) == 0 && channel(t, x, y, 0) < 15, "Crown over water or road");
        check(x < 375 || x > 437 || y < 375 || y > 437, "Crown intersects building");
        check(x < 256 || x > 355 || y < 75 || y > 174, "Crown on playing field");
    }
}
void waterfront() {
    Layer defaults("building");
    defaults.property("render_height", 5, 5);
    defaults.feature(paths({rect(1800, 900, 100, 26), rect(220, 950, 100, 26)}));
    Layer measured("building");
    measured.property("render_height", 5, 31);
    measured.feature(paths({rect(1800, 1200, 100, 26)}));
    Layer river("water");
    river.feature(paths({rect(1550, 100, 500, 3500)}));
    auto data = defaults.tile();
    measured.add(data);
    river.add(data);
    auto t = decodeVectorTile({14, 8297, 5636}, data);
    validate(t);
    check(t.buildings.size() == 3 && t.buildings[0].center.y == 5 && t.buildings[0].equipment.z == 0 &&
              t.buildings[1].center.y > 10 && t.buildings[2].center.y == 31,
          "Waterfront defaults must preserve low floating volumes and reported heights");
}
void bridges() {
    Bytes data;
    Layer deck("transportation");
    deck.text("class", "bridge");
    deck.feature(paths({rect(1500, 1000, 1100, 40)}));
    deck.add(data);
    Layer road("transportation");
    road.text("brunnel", "bridge");
    road.text("class", "primary");
    // The polygon already includes this road. A dry overpass needs no
    // deck. The last road bends immediately outside the water on both ends.
    road.feature(paths({{{1500, 1020}, {2600, 1020}},
                        {{1100, 120}, {3100, 120}},
                        {{1100, 2664}, {1584, 2600}, {2512, 2600}, {3000, 2664}}},
                       true),
                 true);
    road.add(data);
    Layer highway("transportation");
    highway.text("brunnel", "bridge");
    highway.text("class", "motorway");
    highway.feature(paths({{{-64, 1800}, {4160, 1800}}}, true), true);
    highway.add(data);
    Layer train("transportation");
    train.text("class", "rail");
    train.property("layer", 5, 2);
    train.feature(paths({{{1450, 3200}, {2700, 3200}}}, true), true);
    train.add(data);
    check(decodeVectorTile(equator, data).bridges.empty(), "Dry overpasses emitted");
    Layer water("water");
    water.feature(paths({rect(1600, 400, 900, 3200)}));
    water.add(data);
    auto tile = decodeVectorTile(equator, data);
    validate(tile);
    const auto& spans = tile.bridges;
    check(spans.size() == 6, "Missing or duplicate water crossings");
    check(spans[0].flags == 24 && std::abs(spans[0].width - 40 * tile.span / 4096) < .01,
          "Mapped deck width");
    check(spans[1].flags == 8 && spans[2].flags == 0 && spans[3].flags == 16,
          "The approaches should taper at their free ends");
    check(spans[1].end.x - spans[1].begin.x < 18 && spans[3].end.x - spans[3].begin.x < 18,
          "Approach lengths");
    check(spans[4].flags == 2 && std::abs(spans[4].end.x - spans[4].begin.x - tile.span) < .01,
          "Bridge must continue at tile seams");
    check(spans[5].flags == 25 && spans[5].clearance > spans[0].clearance, "Elevated rail crossing");
}
void priority() {
    Layer layer("building");
    std::vector<Path> grid;
    for (int i = 0; i < 17000; i++)
        grid.push_back(rect(i % 150 * 26 + 5, i / 150 * 26 + 5, 14, 14));
    layer.feature(paths(grid));
    layer.property("render_height", 5, 253);
    layer.feature(paths({rect(200, 3000, 160, 100)}));
    auto t = decodeVectorTile(equator, layer.tile());
    validate(t);
    check(t.buildings.size() == maxVectorBuildings && t.buildings.front().center.y == 253,
          "Dense tile must retain the skyline");
    Layer decks("transportation");
    decks.text("class", "secondary");
    decks.text("brunnel", "bridge");
    grid.clear();
    for (int i = 0; i < 2100; i++)
        grid.push_back({{1950, i + 50}, {2100, i + 50}});
    grid.push_back({{10, 3000}, {4090, 3000}});
    decks.feature(paths(grid, true), true);
    auto data = decks.tile();
    Layer water("water");
    water.feature(paths({rect(1700, 0, 700, 4096)}));
    water.add(data);
    auto ranked = decodeVectorTile(equator, data);
    validate(ranked);
    check(ranked.bridges.size() == maxBridgeSpans && ranked.bridges[0].begin.x < -1000,
          "Long crossing dropped in a busy tile");
}
void nightMap() {
    Layer district("landuse"), green("landcover"), lake("water"), road("transportation"), bore("transportation");
    district.text("class","commercial");
    district.feature(paths({rect(0,0,4096,4096)}));
    green.text("class","wood");
    green.feature(paths({rect(1000,1000,2000,2000)}));
    auto hole=rect(1900,1900,200,200);
    std::reverse(hole.begin(),hole.end());
    lake.text("class","lake");
    lake.feature(paths({rect(1500,1500,1000,1000),hole}));
    road.text("class","primary");
    road.feature(paths({{{-24,1604},{4120,1604}}},true),true);
    bore.text("class","primary");
    bore.text("brunnel","tunnel");
    bore.feature(paths({{{-24,2204},{4120,2204}}},true),true);
    for(int z:{10,12}) {
        TileKey key{z,5,1<<(z-1)};
        Bytes pbf;
        for(auto* l:{&road,&district,&bore,&lake,&green})l->add(pbf);
        auto data=decodeNightMap(key,pbf);
        auto land=[&](size_t x){return data.at(2*(200*512+x)+1);};
        check(data.size()==lightBytes && land(20)>180 && land(156)<26 && land(246)==0,"land use priority");
        check(data.at(2*(250*512+250)+1)>0,"dark water respects an island");
        for(int x:{0,197,314,511}) {
            check(data.at(2*(200*512+x))>85,"bridges carry lamp energy to both edges");
            check(!data.at(2*(275*512+x)),"tunnels carry no lamp energy");
        }
        Bytes reversed;
        for(auto* l:{&green,&lake,&bore,&district,&road})l->add(reversed);
        check(data==decodeNightMap(key,reversed),"layer order affects night lighting");
        auto lights=resolveNightLights(key,data);
        auto second=resolveNightLights(key,data);
        check(lights.points.size()>512 && lights.points.size()<=lightsPerTile &&
              lights.points.size()==second.points.size() && lights.offsets.back()==lights.points.size() &&
              !std::memcmp(lights.points.data(),second.points.data(),sizeof(Float4)*second.points.size()),
              "reproducible light placement within budget");
        for (int block=0;block<16;++block) {
            for (size_t j=lights.offsets[block];j<lights.offsets[block+1];++j) {
                auto p=lights.points[j];
                int x=int(p.x*vectorGroundSide), y=int(p.y*vectorGroundSide);
                check((x/128)+4*(y/128)==block && p.w==float(1024+(z==12?64:0)+5),
                      "lamp fetched outside its lighting page");
                int i=2*(y*512+x);
                check((data.at(i)>0 || data.at(i+1)>=190) && (uint32_t(p.z)>>16)>=6,
                      "lamp in dark area or invalid source elevation");
            }
        }
        check(resolveNightLights(key,{}).points.empty(),"invalid light map size");
    }
}
void taxiLights() {
    Layer line("aeroway");
    line.text("class","taxiway");
    line.feature(paths({{{-64,1024},{2048,1024},{2048,4128}}},true),true);
    for (int zoom:{10,12}) {
        LightSources lamps;
        auto map=decodeNightMap({zoom,1,1<<(zoom-1)},line.tile(),&lamps);
        for(size_t i=0;i<map.size();i+=2)
            check(!map[i],"taxiway cannot generate road traffic");
        int green=0,blue=0;
        for (int b=0;b<16;b++) {
            for(size_t i=lamps.offsets[b];i<lamps.offsets[b+1];i++) {
                auto p=lamps.points[i];
                check(p.x>=0 && p.y>=0 && p.x<1 && p.y<1 && int(p.x*4)+int(p.y*4)*4==b &&
                      p.w==1089.f,"taxi light must belong to its local group");
                auto kind=unsigned(p.z)>>16;
                if(kind==254)++green;
                if(kind==255)++blue;
            }
        }
        check(zoom==10?lamps.points.empty():(green>350 && std::abs(green-blue)<5 &&
                    lamps.points.size()==size_t(green+blue) && lamps.points.size()<=lightsPerTile),
                    "inset and edge lights on one level only");
    }
}
void malformed() {
    reject({0x1a, 0x60, 0x01});
    reject({0x1a, 0x03, 0x0a, 0x06, 0x00});
    reject({0x1a, 0x01, 0x0e});
    reject(Bytes(12, 0xff));
    Layer broken("building");
    broken.feature({9, 2, 2, 18, 40, 0, 0, 40});
    reject(broken.tile());
    Layer tags("building");
    Bytes bad;
    field(bad, 2, Bytes{0, 0});
    field(bad, 3, 3);
    field(bad, 4, paths({rect(100, 100, 20, 20)}));
    field(tags.data, 2, bad);
    reject(tags.tile());
    Layer excessive("water");
    for (int i = 0; i < 70; i++)
        excessive.feature(paths({rect(0, 0, 4096, 4096)}));
    reject(excessive.tile());
}
} // namespace

int main() {
    try {
        geographicChecks();
        geometry();
        seams();
        parkland();
        surface();
        Layer brook("waterway");
        brook.text("class","stream");
        brook.feature(paths({{{8,2048},{4088,2048}}},true),true);
        auto creek=decodeVectorTile(equator,brook.tile());
        check(!creek.basins.empty() && creek.basins[256*512+251]==streamBed &&
                  !creek.channels[256*512+251],"stream was tagged as a navigable channel");
        waterfront();
        bridges();
        priority();
        nightMap();
        taxiLights();
        malformed();
        std::puts("Vector projection, courtyards, seams, terrain, canopy, bridges, budgets and wire checks "
                  "passed.");
    } catch (std::exception const& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
