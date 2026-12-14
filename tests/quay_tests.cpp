#include "quays.hpp"
#include "city_stream.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

using namespace frog;
namespace {
constexpr int n = vectorGroundSide;
void check(bool valid, const char* message) {
    if (!valid)
        throw std::runtime_error(message);
}

struct River {
    std::array<CityEntry, 4> entries{};
    CityMap map{};
    Frame frame{};
    Quays quays;
    std::vector<Quay> buffer = std::vector<Quay>(maxQuays);
    Geo anchor{48.855, 2.304, 0};
    River() {
        frame.site.w = 4;
        frame.eye.y = 45;
        frame.rightTan.w = 1;
        map.water = {28.5f, 1, .56f, 3.2f};
    }
    template <class Paint> void tile(int i, int x, int y, Paint paint) {
        auto& e = entries[i];
        e.key = {int(cityZoom), 8296 + x, 5636 + y};
        e.fade = 1;
        e.tile = std::make_unique<VectorTile>();
        auto& t = *e.tile;
        t.key = e.key;
        t.origin = anchor;
        t.span = 1536.;
        t.origin.lat -= y * t.span / (rad * radius);
        t.origin.lon += x * t.span / (rad * radius * std::cos(anchor.lat * rad));
        t.ground.resize(4 * n * n);
        t.surface.resize(n * n);
        for (int row = 0; row < n; ++row)
            for (int col = 0; col < n; ++col)
                t.ground[4 * (row * n + col) + 1] = uint8_t(paint(x * n + col, y * n + row));
        map.transform[i] = {float(t.span * x), float(t.span * y), 1, 1};
    }
    std::span<Quay> sample() {
        auto count = quays.sample(entries, map, frame, buffer);
        check(count <= buffer.size(), "too many instances");
        auto out = std::span(buffer).first(count);
        for (auto& q : out) {
            check(q.grade.x < q.grade.y, "inverted vertical extent");
            for (auto v : {q.ends, q.back, q.grade})
                check(std::isfinite(v.x + v.y + v.z + v.w), "non-finite vertex");
        }
        return out;
    }
    std::vector<Quay> walls() {
        std::vector<Quay> result;
        for (auto& q : sample())
            if (q.grade.w < 4 && q.grade.x < 0)
                result.push_back(q);
        return result;
    }
};

void horizontal() {
    River r;
    auto bank = [](int, int z) { return z < n / 2 ? 255 : 0; };
    r.tile(0, 0, 0, bank);
    auto single = r.walls();
    check(!single.empty(), "no river wall");
    float length = 0;
    for (auto& q : single) {
        check(std::abs(q.ends.y + 2.55f) < .02f && std::abs(q.back.y - 3.5f) < .02f, "shore registration");
        check(q.grade.y == r.map.water.w && q.grade.w == 0, "wrong local profile");
        length += q.ends.z - q.ends.x;
    }
    check(std::abs(length - 1536.f) < .02f, "doubled or missing spans");
    r.tile(1, 1, 0, bank);
    auto joined = r.walls();
    check(joined.size() == 2 * single.size(), "page join changed coverage");
    for (size_t i = 1; i < joined.size(); ++i) {
        auto a = joined[i - 1], b = joined[i];
        check(std::hypot(a.ends.z - b.ends.x, a.ends.w - b.ends.y) < .003f, "gap in face");
        check(std::hypot(a.back.z - b.back.x, a.back.w - b.back.y) < .003f, "gap in pavement");
    }
    r.frame.site.x += 220.f;
    for (int i = 0; i < 2; ++i)
        r.map.transform[i].x += 220.f;
    auto moved = r.walls();
    check(joined.size() == moved.size() && moved[0].ends.x == joined[0].ends.x + 220.f,
          "stale chart position");
    r.buffer.resize(1);
    check(r.sample().size() == 1, "output limit");
    r.frame.site.w = 2;
    check(r.sample().empty(), "wrong world");
    r.frame.site.w = 4;
    r.map.water.y = 0;
    check(r.sample().empty(), "disabled datum");
}

void edgeOwnership() {
    River r;
    auto river = [](int x, int) { return x < n ? 255 : 0; };
    r.tile(0, 0, 0, river);
    check(r.sample().empty(), "false wall at an unloaded boundary");
    r.tile(1, 1, 0, river);
    auto shore = r.walls();
    float length = 0;
    for (auto& q : shore) {
        check(std::abs(q.ends.x - 765.45f) < .01f && q.back.x > 768.f, "wrong page edge or water side");
        length += q.ends.y - q.ends.w;
    }
    check(std::abs(length - 1536.f) < .03f, "page-edge shoreline missing or doubled");
    r.entries[1] = {};
    check(r.sample().empty(), "stale wall after eviction");
    r.tile(1, 1, 0, [](int, int) { return 255; });
    check(r.sample().empty(), "false seam between wet pages");
    r.entries[1] = {};
    r.entries[0] = {};
    check(r.sample().empty(), "evicted page retained");
    r.tile(0, 0, 0, [](int, int y) { return y < n / 2 ? 255 : 0; });
    check(!r.walls().empty(), "same-key reload kept an old mask");
}

void curved() {
    River r;
    auto bend = [](int x, int y) {
        double bank = 211. + .25 * (x - 512.) + 47. * std::sin(.015 * x);
        return int(std::clamp((bank - y) * 255., 0., 255.));
    };
    r.tile(0, 0, 0, bend);
    r.tile(1, 1, 0, bend);
    auto shore = r.walls();
    check(shore.size() > 25, "bank oversimplified");
    for (size_t i = 1; i < shore.size(); ++i) {
        auto a = shore[i - 1], b = shore[i];
        check(std::hypot(a.ends.z - b.ends.x, a.ends.w - b.ends.y) < .003f, "bend mitre opened");
    }
}

void exclusions() {
    for (auto site : std::array<Geo, 2>{{{48.855, 2.313, 0}, {40., -108., 0}}}) {
        River r;
        r.anchor = site;
        r.tile(0, 0, 0,
               [&](int x, int y) { return (site.lon < 0 ? x < n / 2 : std::abs(y - 154) < 2) ? 255 : 0; });
        check(r.sample().empty(), "nonurban or narrow water");
    }
    River r;
    r.tile(0, 0, 0, [](int, int z) { return z < n / 2 ? 255 : 0; });
    std::fill(r.entries[0].tile->surface.begin(), r.entries[0].tile->surface.end(), 32u << 21);
    auto walls = r.walls();
    check(!walls.empty() && walls[0].back.y < 2.f, "back of the apron ignores waterfront footprints");
}

void tightTurns() {
    River r;
    r.tile(0, 0, 0, [](int x, int y) {
        int limit = 250 + (x / 12 % 2 == 0 ? 0 : 4);
        return y < limit ? 255 : 0;
    });
    auto walls = r.walls();
    check(walls.size() > 50, "lost short corners");
    for (auto& q : walls) {
        auto a = q.ends, b = q.back;
        float first = (a.z - a.x) * (b.w - a.y) - (a.w - a.y) * (b.z - a.x);
        float second = (b.z - a.x) * (b.y - a.y) - (b.w - a.y) * (b.x - a.x);
        check(first > 0 && second > 0, "folded top triangles");
    }
    r.map.transform[0].w = .5f;
    auto fading = r.walls();
    check(fading[0].grade.y == r.map.water.w * .5f, "tile fade mismatch");
    r.frame.eye.y = 8000.f;
    check(r.sample().empty(), "altitude cull");
}
void closedRings() {
    River r;
    r.tile(0, 0, 0, [](int x, int y) { return std::abs(x - 241) < 30 && std::abs(y - 234) < 37 ? 0 : 255; });
    auto ring = r.walls();
    check(ring.size() > 12, "missing island");
    check(std::hypot(ring.back().ends.z - ring.front().ends.x, ring.back().ends.w - ring.front().ends.y) <
              .01f,
          "island ring gap");
    River lake;
    lake.tile(0, 0, 0,
              [](int x, int y) { return std::abs(x - 241) < 30 && std::abs(y - 234) < 37 ? 255 : 0; });
    for (size_t i = 2; i < lake.entries[0].tile->ground.size(); i += 4)
        lake.entries[0].tile->ground[i] = 163;
    check(lake.sample().empty(), "lake treated as a river");
}
void terminals() {
    for (int wet : {0, 1, 2}) {
        River r;
        r.tile(0, 0, 0, [&](int, int y) { return wet == 0 || (wet == 1 && y > 256) ? 0 : 255; });
        auto& t = *r.entries[0].tile;
        t.points = {{-20, -4}, {20, -4}, {20, 4}, {-20, 4}};
        Building b{};
        b.center = {0, 5, 0, 24};
        b.axes = {1, 0, 20, 4};
        b.base = -2.2f;
        b.count = 4;
        t.buildings.push_back(b);
        auto blocks = r.sample();
        auto hulls = std::count_if(blocks.begin(), blocks.end(), [](auto& q) { return q.grade.w == 28; });
        check(hulls == (wet == 2 ? 4 : 0), "pontoon footprint or dry building exclusion");
    }
}
void finishes() {
    int city = 0;
    for (auto g :
         std::array<Geo, 4>{{{48.859, 2.29, 0}, {51.507, -.12, 0}, {35.668, 139.781, 0}, {40.71, -74., 0}}}) {
        River r;
        r.anchor = g;
        r.tile(0, 0, 0, [](int, int y) { return y < n / 2 ? 255 : 0; });
        auto out = r.sample();
        auto has = [&](int finish) {
            return std::any_of(out.begin(), out.end(),
                               [&](const Quay& q) { return q.grade.w == city + 4 * finish; });
        };
        check(has(0) && has(1) && has(2), "missing masonry, coping or ironwork");
        check(has(3) == (city >= 2) && has(4) == (city == 2) && has(6) &&
                  has(10) == (city == 1) && has(11) == (city == 0 || city == 3),
              "regional profiles");
        std::array<Float4, maxQuayLights> lights{};
        auto count = quayLights(out, r.map.water.x, lights);
        check(count == std::count_if(out.begin(), out.end(), [&](const Quay& q) {
                  return int(q.grade.w) / 4 == 6;
              }) && count > 2, "one light per glass housing");
        check(quayLights(out, r.map.water.x, std::span(lights).first(1)) == 1, "light buffer limit");
        for (auto& p : std::span(lights).first(count))
            check(p.w == 512 + city && p.y > r.map.water.x + r.map.water.w &&
                      p.y < r.map.water.x + r.map.water.w + 5.3f,
                  "illuminated lamp follows district and water datum");
        auto walk = [&](double north) {
            Geo p = g;
            p.lat += north / (rad * radius);
            return r.quays.floor(r.entries, p, r.map.water, r.map.water.x);
        };
        check(walk(1.9) > r.map.water.x + 3.1f && walk(-1.2) > r.map.water.x + 3.1f,
              "promenade supports the camera on both sides of the contour");
        check(walk(3.1) == r.map.water.x && walk(-5.7) == r.map.water.x, "floor limited to walkway");
        ++city;
    }
}
} // namespace

int main() {
    horizontal();
    edgeOwnership();
    curved();
    exclusions();
    tightTurns();
    closedRings();
    terminals();
    finishes();
    std::cout << "Quay registration, page joins, urban exclusions and details passed\n";
}
