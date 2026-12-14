#include "vector_wire.hpp"
#include "street_furniture.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>

using namespace frog;
using namespace frog::vector_tile;
namespace {
void check(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
struct Plan {
    TileBuilder builder{{14, 4824, 6157}};
    void line(double x, double y, double u, double v, std::string_view kind = "minor", unsigned layer = 0,
              bool gravel = false) {
        double scale = 1. / builder.metresPerPixel();
        Vertex path[] = {{256 + x * scale, 256 + y * scale}, {256 + u * scale, 256 + v * scale}};
        Attributes detail{Layer::transportation, kind};
        detail.layerIndex = int(layer);
        detail.paving = gravel ? Paving::loose : Paving::unknown;
        detail.id = 37;
        builder.line(detail, path);
    }
    void finish() {
        auto before = builder.out.streets;
        builder.finishStreets();
        auto& out = builder.out;
        check(out.streets == before, "CPU street seed changed");
        check(out.streetPaint.size() <= 4 * maxStreetLines && out.streetPaint.size() % 4 == 0,
              "fixed slot exceeded");
        for (size_t i = 0; i < out.streets.size(); i++) {
            auto& line = out.streets[i];
            auto& words = out.streetPaint;
            check(words[4 * i] == line.a && words[4 * i + 1] == line.b && words[4 * i + 2] == line.traits,
                  "misaligned line");
            check((words[4 * i + 3] & 127u) == ((line.seed >> 8) & 127u), "swatch");
            unsigned begin = header(i) >> 15;
            check(!count(i) || (begin >= out.streets.size() * 4 && begin + count(i) <= words.size()),
                  "bad record pointer");
        }
    }
    uint32_t header(size_t i) const { return builder.out.streetPaint.at(i * 4 + 3); }
    unsigned count(size_t i) const { return header(i) >> 12 & 7u; }
    uint32_t mark(size_t i, unsigned k = 0) const {
        check(k < count(i), "missing approach");
        return builder.out.streetPaint.at((header(i) >> 15) + k);
    }
    float distance(size_t i, unsigned k = 0) const { return (mark(i, k) & 65535) * .125f - 32.f; }
};
void branches() {
    Plan p;
    p.line(-60, 0, 60, 0, "primary");
    p.line(-20, -60, -20, 60);
    p.line(25, -60, 25, 0, "secondary");
    p.finish();
    check(p.count(0) == 2 && p.count(1) == 1 && p.count(2) == 1, "shared ends and through crossings");
    check(p.distance(0) == 40 && p.distance(0, 1) == 85 && p.distance(2) == 60, "along distance");
    check((p.mark(0) >> 16 & 127u) == 38 && (p.mark(2) >> 16 & 127u) == 64, "setback uses cutting road");
    check((p.mark(0) >> 28) == 3 && (p.mark(0, 1) >> 28) == 7, "major and minor approaches");
    check((p.header(0) >> 8 & 7u) == 3, "local paint");
}
void continuity() {
    Plan p;
    p.line(-40, 0, -7, 0);
    p.line(-2, 0, -7, 0);
    p.line(-2, 0, 0, 0);
    p.line(0, 0, 24, 0);
    p.line(0, 0, 2, 40);
    p.finish();
    check(p.count(2) == 1 && p.count(3) == 1 && p.count(4) == 1, "T junction missed");
    check(std::abs(p.distance(0) - 40) < .14f && std::abs(p.distance(1) + 2) < .14f,
          "lost approach through bend");
    check((p.mark(3) >> 23 & 31u) > 16 && (p.mark(4) >> 23 & 31u) < 16, "skew sign");
}
void clearances() {
    Plan p;
    p.line(-40, 0, 40, 0);
    p.line(-6, -20, -6, 20);
    p.line(6, -20, 6, 20);
    p.finish();
    check(p.count(0) == 2 && (p.mark(0) >> 28) == 1 && (p.mark(0, 1) >> 28) == 2, "overlapping stripes");
    Plan b;
    b.line(-30, 0, 0, 0);
    b.line(0, 0, 0, 40);
    b.line(-24, -15, -24, 60, "minor", 1);
    b.line(-12, -15, -12, 60, "rail");
    b.line(-6, -15, -6, 60, "minor", 0, true);
    b.finish();
    for (unsigned i = 0; i < 5; i++)
        check(!b.count(i), "bend, overpass, rail or dirt crossing");
    check(b.header(4) & 2048u, "gravel tag");
}
void paths() {
    Plan p;
    p.line(-60, 0, 60, 0);
    Vertex stem[] = {{253, 223}, {253, 282}};
    Attributes path{Layer::transportation, "path", "footway"};
    p.builder.line(path, stem);
    path.detail = "steps";
    p.builder.line(path, stem);
    path.detail = "footway";
    path.layerIndex = 1;
    p.builder.line(path, stem);
    path.layerIndex = 0;
    wire::property(path, "surface", {"unpaved"});
    p.builder.line(path, stem);
    p.finish();
    auto& out = p.builder.out;
    check(out.streets[1].groundWalk() && !out.streets[2].groundWalk() && !out.streets[3].groundWalk(),
          "only paths on the terrain carry pedestrians");
    check((p.header(2) & 128u) && (p.header(4) & 2048u), "stair and unpaved path");
    check((out.surface[256 * 512 + 253] & 65535u) == 1, "a path erased the carriageway");
    check((out.surface[231 * 512 + 253] & 65535u) == 2, "missing path in surface lookup");
    check(p.count(0) == 0, "a path was marked as an urban road");

    // Exercise area paving without disturbing the road index or the
    // silhouette and swatch of a real building, in either layer order.
    Polygon court{{{220, 220}, {236, 220}, {236, 233}, {220, 233}}, {4}};
    auto& roof = out.surface[226 * 512 + 228];
    auto& plaza = out.surface[225 * 512 + 228];
    roof = 55u << 21 | 17u << 16 | 1u;
    plaza = 2;
    p.builder.polygon({Layer::transportation, "path", "pedestrian"}, court);
    check(roof == (55u << 21 | 17u << 16 | 1u), "a plaza erased the skyline");
    check(plaza == (3u << 19 | 3u << 16 | 2u), "incorrect paving region or line id");
    Attributes tower{Layer::buildings, "building"};
    tower.height = 30;
    p.builder.polygon(tower, court);
    check((plaza >> 21) == 60 && (plaza & 65535u) == 2, "lower plaza prevented a real roof");
}

void localSurfaces() {
    Plan old;
    old.builder.out.origin = {48.886, 2.34};
    old.line(0, -40, 0, 40);
    old.line(15, -40, 15, 40, "primary");
    old.line(30, -40, 30, 40, "minor", 0, true);
    Attributes hard{};
    wire::property(hard, "surface", {"asphalt"});
    old.line(45, -40, 45, 40);
    old.builder.streetDetails.back().paving = hard.paving;
    old.finish();
    check((old.header(0) & 128u) && !(old.header(1) & 128u) && !(old.header(2) & 128u) &&
              !(old.header(3) & 128u),
          "historic setts applied to the wrong street class");
    Plan modern;
    modern.builder.out.origin = {48.873, 2.332};
    modern.line(0, -40, 0, 40);
    Attributes stone{};
    wire::property(stone, "surface", {"sett"});
    modern.line(15, -40, 15, 40);
    modern.builder.streetDetails.back().paving = stone.paving;
    modern.finish();
    check(modern.header(1) & 128u, "a reported stone finish was ignored");
    check(!(modern.header(0) & 128u) && ((modern.header(0) >> 8) & 7u) == 2, "old district leaked");
}

void furniture() {
    using namespace frog::street;
    static_assert(Taxi == 8 && Mast == 28 && Green == 42 && ManhattanHydrant == 43);
    Plan p;
    p.builder.out.origin = {0, 0};
    p.line(-140, 0, 140, 0);
    p.finish();
    auto& tile = p.builder.out;
    auto site = [](float x, Kind kind, float z = 4.34f) { return Prop{Pose{{x, z}, {1, 0}}, {kind, 0}}; };
    auto pixel = [&](float x) {
        int i = int(256. + x * 512 / tile.span), j = int(256. + 4.34 * 512 / tile.span);
        return 512 * j + i;
    };
    tile.ground[4 * pixel(40) + 1] = 255;
    tile.surface[pixel(60)] |= 1u << 21;
    tile.trees.push_back({{80, 4.2f}, 1});
    std::vector<Prop> placed{site(-60, Mast), site(20, Sedan, 2.48f)};
    std::array proposals{site(-60, PillarBox),       site(-40, PillarBox),
                         site(-21, PillarBox),       site(-5, ManhattanBasket, 1.2f),
                         site(1, ParisPosts),        site(1.1f, TokyoGuard),
                         site(20, ManhattanHydrant), site(40, ParisBasket),
                         site(60, WestminsterBin),   site(80, ParisBasket),
                         site(105, TokyoGuard),      site(-110, TokyoGuard, 8.f)};
    installFurniture(placed, proposals, tile);
    check(placed.size() == 5 && placed[2].look.kind == PillarBox && placed[3].look.kind == ParisPosts &&
              placed[4].look.kind == TokyoGuard,
          "fixture conflicts with traffic, trees, walls or water");
}

void limits() {
    Plan p;
    p.line(-40, 0, 40, 0);
    p.line(0, -40, 0, 40);
    auto& lines = p.builder.out.streets;
    auto& details = p.builder.streetDetails;
    lines.resize(maxStreetLines - 1, StreetLine{0, 1, 260, 0});
    details.resize(lines.size());
    p.finish();
    check(p.count(0) == 1 && p.count(1) == 1, "full page boundary");
    p.builder.out.streetPaint.clear();
    lines.resize(maxStreetLines, StreetLine{0, 2, 260, 0});
    details.resize(lines.size());
    p.finish();
    check(!p.count(0) && !p.count(1), "overflow not dropped");
}
} // namespace
int main() {
    try {
        branches();
        continuity();
        clearances();
        paths();
        localSurfaces();
        furniture();
        limits();
        std::cout << "Street approaches, paths, plazas, furniture and upload limits passed\n";
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
