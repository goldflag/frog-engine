#include "city_stream.hpp"
#include "distant.hpp"
#include "manhattan_survey.hpp"
#include "picking.hpp"
#include "regions.hpp"
#include "tile_fixture.hpp"

#include <cmath>
#include <unordered_map>
#include <unordered_set>

namespace {
using namespace test_tiles;
constexpr TileKey block{14, 4824, 6158};
constexpr TileKey parent{13, 2412, 3079};

void word(Bytes& bytes, unsigned v) {
    bytes.push_back(uint8_t(v));
    bytes.push_back(uint8_t(v >> 8));
}
void value(Bytes& bytes, uint32_t v) {
    word(bytes, v);
    word(bytes, v >> 16);
}
Bytes layer(const Bytes& body) {
    uint32_t hash = 2166136261u;
    for (auto b : body)
        hash = (hash ^ b) * 16777619u;
    Bytes data{'F', 'M', 'S', '2'};
    value(data, 1);
    value(data, uint32_t(body.size()));
    value(data, hash);
    data.insert(data.end(), body.begin(), body.end());
    return data;
}
Bytes lot() {
    Bytes data;
    word(data, 3);
    for (unsigned x : {32768, 34950, 34972}) {
        word(data, x);
        word(data, 32768);
        data.insert(data.end(), {55, 14, 5});
    }
    value(data, 21);
    data.insert(data.end(), {3, 2});
    word(data, 800);
    data.insert(data.end(), 5, 0);
    auto volume = [&](unsigned base, unsigned roof, int x, int d) {
        word(data, base);
        word(data, roof);
        data.insert(data.end(), {1, 4});
        for (auto v : {x - d, -d, x + d, -d, x + d, d, x - d, d})
            word(data, v);
    };
    volume(0, 153, 0, 550);
    volume(153, 800, 220, 165);
    return data;
}
void optionalLayer() {
    Scratch scratch;
    auto path = scratch.path / "survey";
    ManhattanSurvey file;
    require(!file.load(path), "missing optional survey");
    auto data = lot();
    Bytes body{14};
    word(body, block.x);
    word(body, block.y);
    value(body, uint32_t(data.size()));
    body.insert(body.end(), data.begin(), data.end());
    auto good = layer(body);
    write(path, good);
    require(file.load(path) && std::ranges::equal(file.page(block), data) && file.page(parent).empty(),
            "survey directory lookup");
    auto bad = good;
    bad.back() ^= 4;
    write(path, bad);
    require(!file.load(path) && file.page(block).empty(), "checksum and reload");
    good.pop_back();
    write(path, good);
    require(!file.load(path), "truncated optional survey");
    body[0] = 12;
    write(path, layer(body));
    require(!file.load(path), "incorrect zoom");
    body[0] = 14;
    body[5] += 1;
    write(path, layer(body));
    require(!file.load(path), "out of bounds page");
    data.pop_back();
    auto empty = decodeVectorTile(block, {}, data);
    require(empty.buildings.empty() && empty.trees.empty() && empty.points.empty(),
            "partial survey contaminated map");
}

void stack() {
    using namespace architecture;
    for (unsigned age = 1; age <= 6; ++age) {
        SurveyWall wall{age, 430.f, age == 3};
        unsigned code = NewYork | (unsigned(Brick) << 4) | (unsigned(Gravel) << 7) | wall.packed();
        auto decoded = SurveyWall::unpack(uint32_t(float(code)));
        require(decoded.period == age && decoded.height == 430.f && decoded.pilasters == wall.pilasters &&
                    decoded.packed() == wall.packed() && !Roofline::unpack(code).rise,
                "inexact survey facade word");
    }
    Roofline stepped{Setback, 3.25f, 4.25f};
    unsigned sectionCode = NewYork | stepped.packed();
    require(!SurveyWall::unpack(sectionCode).period &&
                Roofline::unpack(sectionCode).packed() == stepped.packed(),
            "a roof pitch leaked into the construction period");
    auto data = lot();
    constexpr size_t use = 2 + 3 * 7 + 4;
    data[use] = 3 | 8;
    auto apartment = decodeVectorTile(block, {}, data);
    require(apartment.buildings.size() == 2 && (apartment.buildings.front().paint & (1u << 24)) &&
                (apartment.buildings.back().paint & (1u << 24)),
            "residential-only ground floor");
    data[use] = 3 | 16;
    auto tile = decodeVectorTile(block, {}, data);
    require(tile.buildings.size() == 2 && tile.identities.size() == 2, "two-level building");
    const auto& foot = tile.buildings.front();
    const auto& roof = tile.buildings.back();
    require(foot.base < 0 && foot.center.y == roof.base && roof.center.y == 80.f && foot.seed == roof.seed &&
                foot.paint == roof.paint && !(foot.paint & ((1u << 26) | (1u << 24))),
            "seam or finish mismatch");
    for (const auto& b : tile.buildings) {
        auto code = uint32_t(b.equipment.w);
        auto wall = architecture::SurveyWall::unpack(code);
        auto section = architecture::Roofline::unpack(code);
        require(wall.period == 3 && wall.height == 80.f && section.profile == architecture::Flat &&
                    section.run == 0 && section.rise == 0 && architecture::roofRise(b) == 0,
                "survey wall moved the flat roof or lost its common storey grid");
    }
    require(roof.equipment.z < 0 && roof.equipment.x == foot.center.x && roof.equipment.y == foot.center.z &&
                roof.center.x - foot.center.x > 6,
            "shared terrain anchor");
    require(tile.trees.size() == 1 && (tile.trees[0].traits & VectorTree::curbside) &&
                (tile.trees[0].traits & 255u) == 55 && ((tile.trees[0].traits >> 13u) & 63u) == 14,
            "reject duplicate or enclosed census trunks");
    struct Grade : HeightLayer {
        double lon{};
        double sample(Geo g, double, double) const override { return 10. + 42000. * (g.lon - lon); }
    } grade;
    grade.lon = tile.origin.lon;
    Terrain terrain;
    terrain.pages = &grade;
    auto at = tileLocation(tile, {roof.center.x, roof.center.z});
    auto ray = pickVectorTile(tile, terrain, position(at.lat, at.lon, 150.), tangent(at).up * -1.);
    require(ray && ray->feature == tile.identities.back() && std::abs(ray->distance - 60.) < .02,
            "picking follows common base across slope");

    Bytes far;
    value(far, 21);
    far.push_back(3);
    for (auto v : {-40, -120, 0})
        word(far, v);
    far.push_back(2);
    for (auto v : {-40, -120, 200, 200, 153, 32, -120, 62, 62, 800})
        word(far, v);
    VectorTile t;
    t.key = parent;
    t.origin = tile.origin;
    t.span = tile.span * 2.;
    t.buildings.resize(1);
    ManhattanSurvey::skyline(t, std::span(far).first(far.size() - 1));
    require(!t.surveyedSkyline && t.buildings.size() == 1, "truncated skyline should preserve map");
    ManhattanSurvey::skyline(t, far);
    require(t.surveyedSkyline && t.buildings.size() == 2 && t.buildings[1].base == foot.center.y,
            "replace intersecting background block");
    for (auto& b : t.buildings) {
        auto wall = SurveyWall::unpack(uint32_t(b.equipment.w));
        require(!b.bin && b.seed == foot.seed && b.equipment.x < 0 && b.equipment.y < 0 && b.equipment.z < 0,
                "matched fade rank and child quadrant across a seam");
        require(wall.period == 3 && wall.height == 80.f && !wall.pilasters,
                "skyline lost the building grid or requested near geometry");
    }
}

VectorTile installedPage(const fs::path& dir, TileKey key) {
    Scratch scratch;
    TileReader<VectorTile> reader(scratch.path, false, 0, dir);
    std::array<TileKey, 1> keys{key};
    reader.request(keys);
    std::optional<VectorTile> result;
    waitFor(
        [&] {
            result = reader.pop();
            return result.has_value();
        },
        "packaged survey tile");
    return std::move(*result);
}
void installed(const fs::path& data) {
    auto path = data / "manhattan-survey.bin";
    if (!fs::is_regular_file(path))
        return;
    ManhattanSurvey survey;
    require(survey.load(path), "invalid packaged survey");
    std::unordered_map<uint32_t, TileKey> owners;
    std::unordered_set<uint64_t> unique;
    unsigned fifth = 0, piers = 0, caps = 0, roots = 0, distant = 0, trees = 0;
    float height = 0;
    for (int x = 4822; x <= 4830; ++x)
        for (int y = 6149; y <= 6162; ++y) {
            TileKey k{14, x, y};
            auto bytes = survey.page(k);
            if (bytes.empty())
                continue;
            auto tile = decodeVectorTile(k, {}, bytes);
            require(tile.identities.size() == tile.buildings.size() &&
                        tile.buildings.size() <= maxVectorBuildings &&
                        tile.points.size() <= maxVectorPoints && tile.triangles.size() <= maxVectorIndices,
                    "near slot budget");
            for (auto t : tile.trees)
                trees += (t.traits & VectorTree::curbside) != 0;
            std::unordered_map<uint32_t, Point> anchors;
            for (size_t i = 0; i < tile.buildings.size(); ++i) {
                auto& b = tile.buildings[i];
                uint64_t id = tile.identities[i];
                require(unique.insert(id).second && b.count >= 3 && b.center.y > b.base &&
                            std::isfinite(b.center.w) && b.first + b.count <= tile.points.size() && b.bin &&
                            b.roof + 3 * (b.count - 2) <= tile.triangles.size(),
                        "unique complete volume");
                for (unsigned index = 0; index < 3 * (b.count - 2); ++index)
                    require(tile.triangles[b.roof + index] < b.count, "invalid cap triangulation");
                if (b.base < 0) {
                    owners[b.seed] = k;
                    anchors[b.seed] = {b.center.x, b.center.z};
                    ++roots;
                } else {
                    auto p = anchors.at(b.seed);
                    require(b.equipment.z < 0 && p.x == b.equipment.x && p.z == b.equipment.y,
                            "orphaned setback");
                }
                auto wall = architecture::SurveyWall::unpack(uint32_t(b.equipment.w));
                if (wall.pilasters) {
                    require(wall.period == 3 && b.base > 0 && b.bin < farTree &&
                                b.count * (9 + architecture::SurveyWall::pierVertices) <= shapes[b.bin] * 9,
                            "stone piers exceed the assigned vertex batch");
                    if ((id >> 8 & 0xffffffu) == 35492)
                        ++piers;
                }
                if (b.equipment.z < -1.7f) {
                    auto p = equipment(tile.points.data() + b.first, tile.triangles.data() + b.roof, b.count,
                                       {b.center.x, b.center.z});
                    require(b.base > 0 && p.x == b.center.x && p.y == b.center.z && p.z == -b.equipment.z &&
                                std::abs(wall.height - b.center.y) < .6f,
                            "upper plant misses the terminal cap");
                    ++caps;
                }
                if ((id >> 8 & 0xffffffu) == 35492) {
                    ++fifth;
                    height = std::max(height, b.center.y);
                }
            }
        }
    require(roots > 40000 && unique.size() > 90000 && trees > 12000,
            "Manhattan footprint or census coverage");
    require(fifth >= 12 && height > 210.f && height < 225.f && piers, "500 Fifth Avenue terraces and piers");
    require(caps, "missing rooftop plant on surveyed towers");
    for (int x = 2411; x <= 2415; ++x)
        for (int y = 3074; y <= 3081; ++y) {
            TileKey k{13, x, y};
            auto page = survey.page(k);
            if (page.empty())
                continue;
            auto base = decodeDistant(k, {});
            VectorTile tile;
            tile.key = k;
            tile.origin = base.origin;
            tile.span = base.span;
            tile.buildings.resize(distantLimit);
            for (auto& b : tile.buildings)
                b.center.x = float(tile.span * .5);
            ManhattanSurvey::skyline(tile, page);
            require(tile.surveyedSkyline && tile.buildings.size() <= distantLimit, "parent slot budget");
            for (const auto& b : tile.buildings)
                if (b.equipment.z < 0) {
                    auto found = owners.find(b.seed);
                    require(found != owners.end() && found->second.x == 2 * x + (b.equipment.x >= 0) &&
                                found->second.y == 2 * y + (b.equipment.y >= 0),
                            "distant tower missing matched child");
                    ++distant;
                }
        }
    require(distant > 2000, "incomplete skyline");
    auto dir = data / "vectors";
    if (fs::is_regular_file(dir / "13/2412/3078.city"))
        require(installedPage(dir, {13, 2412, 3078}).surveyedSkyline, "worker skipped distant overlay");
    if (fs::is_regular_file(dir / "14/4825/6157.city")) {
        auto midtown = installedPage(dir, {14, 4825, 6157});
        require(std::any_of(midtown.trees.begin(), midtown.trees.end(),
                            [](auto t) { return t.traits & VectorTree::curbside; }),
                "worker skipped street census");
        require(std::any_of(midtown.buildings.begin(), midtown.buildings.end(),
                            [](auto b) { return b.equipment.z < 0; }),
                "worker skipped surveyed setbacks");
    }
}

} // namespace
int main(int argc, char* argv[]) try {
    optionalLayer();
    stack();
    if (argc > 1)
        installed(argv[1]);
    return 0;
} catch (const std::exception& e) {
    std::cerr << e.what() << '\n';
    return 1;
}
