#include "distant.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace {
using namespace frog;
using Bytes = std::vector<uint8_t>;
using XY = std::array<int, 2>;
using Ring = std::vector<XY>;
constexpr TileKey equator{13, 4096, 4096};

void check(bool pass, const char* why) {
    if (!pass)
        throw std::runtime_error(why);
}
void reject(const Bytes& pbf, TileKey key = equator) {
    try {
        (void)decodeDistant(key, pbf);
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error("Accepted malformed skyline page");
}

// Small MVT writer for offline coverage of the actual wire decoder.
void number(Bytes& out, uint64_t n) {
    while (n >= 128) {
        out.push_back(uint8_t(n | 128));
        n >>= 7;
    }
    out.push_back(uint8_t(n));
}
void field(Bytes& out, uint32_t id, uint64_t value) {
    number(out, id * 8);
    number(out, value);
}
void field(Bytes& out, uint32_t id, const Bytes& value) {
    number(out, id * 8 + 2);
    number(out, value.size());
    out.insert(out.end(), value.begin(), value.end());
}
Bytes geometry(const std::vector<Ring>& rings, bool line = false) {
    XY previous{};
    Bytes result;
    for (auto& ring : rings) {
        number(result, 9);
        for (size_t i = 0; i < ring.size(); ++i) {
            if (i == 1)
                number(result, 8 * (ring.size() - 1) + 2);
            for (int j = 0; j < 2; ++j) {
                int delta = ring[i][j] - previous[j];
                number(result, delta < 0 ? -2 * delta - 1 : 2 * delta);
            }
            previous = ring[i];
        }
        if (!line)
            number(result, 15);
    }
    return result;
}
Ring box(int x, int y, int w, int h) {
    return {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
}
void layer(Bytes& out, std::string_view name, const Bytes& path, std::string_view kind = {},
           bool line = false, unsigned extent = 4096) {
    Bytes data, f;
    if (!kind.empty()) {
        Bytes value;
        field(value, 1, Bytes(kind.begin(), kind.end()));
        field(data, 3, Bytes{'c', 'l', 'a', 's', 's'});
        field(data, 4, value);
        field(f, 2, Bytes{0, 0});
    }
    field(f, 3, line ? 2 : 3);
    field(f, 4, path);
    field(data, 2, f);
    field(data, 1, Bytes(name.begin(), name.end()));
    field(data, 5, extent);
    field(data, 15, 2);
    field(out, 3, data);
}
void validate(const DistantPage& page) {
    check(page.blocks.size() <= distantLimit, "Skyline buffer overflow");
    for (const auto& b : page.blocks) {
        auto p = b.shape, s = b.size;
        check(std::max(std::abs(p.x), std::abs(p.y)) < page.span * .501, "Centre outside tile");
        check(std::abs(p.z * p.z + p.w * p.w - 1.) < .00001, "Invalid footprint axis");
        check(s.x > 0 && s.y > 0 && s.x <= 45 && s.y <= 45 && s.z > 0 && s.z < 80, "Implausible block");
        check(s.w > 0 && s.w <= 0xffffff && std::floor(s.w) == s.w, "Expected a numeric RGB colour");
    }
}
void projection() {
    auto p = decodeDistant(equator, {});
    check(p.key == equator && p.blocks.empty(), "Empty ocean");
    check(p.span > 4886 && p.span < 4887 && p.origin.lat < 0 && p.origin.lon > 0, "Equatorial projection");
    auto polar = decodeDistant({13, 0, 0}, {});
    check(polar.span > 420 && polar.span < 430 && polar.origin.lat > 85 && polar.origin.lon < -179.9,
          "Polar projection");
    Bytes input;
    layer(input, "building", geometry({box(1024, 3072, 48, 32), box(-64, -64, 56, 56)}));
    p = decodeDistant(equator, input);
    validate(p);
    check(p.blocks.size() == 1, "Neighbour buffer duplicated");
    auto b = p.blocks.front();
    check(std::abs(b.shape.x / p.span * 4096 + 1000) < .1 && std::abs(b.shape.y / p.span * 4096 - 1040) < .1,
          "Expected east and south from cell centre");
    Bytes twice;
    layer(twice, "building", geometry({box(2048, 6144, 96, 64)}), {}, false, 8192);
    auto q = decodeDistant(equator, twice);
    check(q.blocks.size() == 1 && std::memcmp(&b, q.blocks.data(), sizeof(b)) == 0, "Extent normalization");
}
void footprint() {
    Bytes input;
    Ring angled{{1600, 1900}, {1640, 1930}, {1622, 1954}, {1582, 1924}};
    layer(input, "building", geometry({angled}));
    auto p = decodeDistant(equator, input);
    validate(p);
    check(p.blocks.size() == 1 && std::abs(p.blocks.front().shape.w - .6f) < .001f, "Street alignment");

    input.clear();
    auto hole = box(1792, 1792, 512, 512);
    std::reverse(hole.begin(), hole.end());
    layer(input, "building", geometry({box(1536, 1536, 1024, 1024), hole, box(128, 128, 128, 128)}));
    p = decodeDistant(equator, input);
    validate(p);
    check(p.blocks.size() > 24, "Merged footprints need smaller volumes");
    double area = 0;
    bool separate = false;
    for (auto& b : p.blocks) {
        check(std::abs(b.shape.x) - b.size.x >= p.span / 16 || std::abs(b.shape.y) - b.size.y >= p.span / 16,
              "Filled courtyard");
        separate |= b.shape.x < -.4 * p.span && b.shape.y < -.4 * p.span;
        area += 4 * b.size.x * b.size.y;
    }
    check(separate && area > .035 * p.span * p.span, "Sparse or missing MultiPolygon");
}
void exclusion() {
    Bytes footprints, masks;
    layer(footprints, "building", geometry({box(1536, 1536, 1024, 1024)}));
    layer(masks, "water", geometry({box(1600, 1024, 128, 2048)}));
    layer(masks, "landcover", geometry({box(2048, 2048, 512, 512)}), "grass");
    layer(masks, "landuse", geometry({box(2048, 1536, 512, 128)}), "park");
    layer(masks, "transportation", geometry({{{1024, 1920}, {3072, 1920}}}, true), "primary", true);
    Bytes input = footprints;
    input.insert(input.end(), masks.begin(), masks.end());
    masks.insert(masks.end(), footprints.begin(), footprints.end());
    auto p = decodeDistant(equator, input), q = decodeDistant(equator, masks);
    validate(p);
    check(!p.blocks.empty() && p.blocks.size() == q.blocks.size() &&
              std::memcmp(p.blocks.data(), q.blocks.data(), p.blocks.size() * sizeof(SkylineBlock)) == 0,
          "Layer order changed silhouette");
    for (auto& b : p.blocks) {
        double x = b.shape.x / p.span * 4096 + 2048, y = b.shape.y / p.span * 4096 + 2048;
        check(x < 1600 || x > 1728, "Over river");
        check(x < 2048 || (y < 2048 && y > 1664), "Over park");
        check(std::abs(y - 1920) > b.size.y / p.span * 4096, "Crossed arterial road");
    }
}
void capacity() {
    std::vector<Ring> blocks;
    for (int y = 16; y < 4096; y += 64)
        for (int x = 16; x < 4096; x += 64)
            blocks.push_back(box(x, y, 32, 32));
    Bytes input;
    layer(input, "building", geometry(blocks));
    auto p = decodeDistant(equator, input), q = decodeDistant(equator, input);
    validate(p);
    check(p.blocks.size() == distantLimit && p.blocks.size() == q.blocks.size(), "Dense tile limit");
    check(std::memcmp(p.blocks.data(), q.blocks.data(), p.blocks.size() * sizeof(SkylineBlock)) == 0,
          "Unstable visual estimates");
    bool different = false;
    unsigned quadrants = 0;
    for (auto& b : p.blocks) {
        different |= b.size.w != p.blocks[0].size.w && b.size.z != p.blocks[0].size.z;
        quadrants |= 1u << (int(b.shape.x > 0) + 2 * int(b.shape.y > 0));
    }
    check(different && quadrants == 15, "Dense selection lost variation or a neighbourhood");
    auto london = decodeDistant({13, 4093, 2723}, input);
    auto tokyo = decodeDistant({13, 7274, 3225}, input);
    validate(london);
    validate(tokyo);
    check(!london.blocks.empty() && !tokyo.blocks.empty() &&
              london.blocks.front().size.w != tokyo.blocks.front().size.w,
          "Expected region-specific materials");
}
void malformed() {
    reject({}, {14, 0, 0});
    reject({}, {13, 8192, 0});
    reject({}, {13, 0, -1});
    reject(Bytes((8u << 20) + 1, 0));
    reject({0x1a, 0x12, 0});
    reject(Bytes(12, 0xff));
    Bytes input;
    layer(input, "building", {9, 2, 2, 18, 40, 0, 0, 40});
    reject(input);
    input.clear();
    layer(input, "building", geometry({box(0, 0, 32, 32)}), {}, false, 1);
    reject(input);
    input.clear();
    Bytes longRing{9, 0, 0};
    number(longRing, (65536u << 3) | 2);
    layer(input, "building", longRing);
    reject(input);
    input.clear();
    layer(input, "building", geometry({box(0, 0, 20000, 32)}));
    reject(input);
    input.clear();
    for (int i = 0; i < 129; ++i)
        layer(input, "building", geometry({box(128, 128, 16, 16)}));
    reject(input);
    input.clear();
    layer(input, "water", geometry(std::vector<Ring>(70, box(0, 0, 4096, 4096))));
    reject(input);
}
} // namespace

int main() {
    try {
        projection();
        footprint();
        exclusion();
        capacity();
        malformed();
        std::puts("Distant projection, footprints, masks, variation, budget and wire checks passed.");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
