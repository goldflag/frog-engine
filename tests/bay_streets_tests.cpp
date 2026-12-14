#include "bay_streets.hpp"
#include <iostream>
#include <limits>

namespace {
using namespace frog;
void check(bool ok, const char* why) {
    if (!ok)
        throw std::runtime_error(why);
}

void fixture() {
    // One occupied 384 m page. A westbound street spans its first two
    // cells. Both 16-bit components of the displacement are negative.
    constexpr uint32_t dir = 8 + 5, page = dir + 4096, pool = page + 257, end = pool + 2;
    std::vector<uint32_t> w{0x31545342,
                            end,
                            1,
                            dir,
                            page,
                            pool,
                            24,
                            16,
                            37 * 32,
                            13 * 32,
                            0xff00fce0u,
                            (80u << 16) | 4096u | (2u << 8) | 50u,
                            (231u << 16) | (58u << 8) | 40u};
    w.resize(page);
    w[dir + 32 * 64 + 32] = page;
    w.insert(w.end(), {pool, pool + 1});
    w.resize(pool, end);
    w.resize(end);
    BayStreets streets(w);
    check(streets.size() == 1 && streets.words().size() == end, "GPU prefix size");
    check(streets.name(0).empty() && BayStreets{}.name(0).empty(), "optional names");
    BayStreet s = streets[0];
    check(s.a.x == 37 && s.a.z == 13 && s.b.x == 12 && s.b.z == 5, "signed endpoints");
    check(s.kind == BayStreet::Tertiary && s.oneWay && !s.closed && s.half == 5 && s.along == 1.25f,
          "street traits");
    check(s.junctionA == 4 && std::abs(s.junctionB - 5.8f) < 1e-5f && s.seed == 231, "approach geometry");
    std::vector<uint32_t> ids;
    for (auto p : {s.a, s.b, Point{24, 11}}) {
        streets.nearby(p, 0, ids);
        check(ids.size() == 1 && ids[0] == 0, "chart cell");
    }
    streets.nearby({-1, 5}, 36, ids);
    check(ids.size() == 1 && ids[0] == 0, "deduplicate crossing a page boundary");
    for (auto p :
         {Point{-1, 5}, Point{48, 5}, Point{12288, 0}, Point{0, std::numeric_limits<float>::infinity()}}) {
        streets.nearby(p, 0, ids);
        check(ids.empty(), "empty or invalid chart address");
    }
    auto rejects = [&](uint32_t i, uint32_t value) {
        auto bad = w;
        bad[i] = value;
        try {
            BayStreets test(std::move(bad));
        } catch (const std::runtime_error&) {
            return;
        }
        throw std::runtime_error("invalid street packing accepted");
    };
    rejects(2, ~0u);            // impossible segment count
    rejects(10, 0);             // zero-length line
    rejects(dir, ~0u);          // invalid page
    rejects(page + 1, end + 1); // missing reference
    rejects(pool, 1);           // invalid segment id
    // Insert the optional name table without changing geometry. The odd
    // final segment has no partner in the upper half of its index word.
    w.insert(w.begin() + dir, {0x314d414e, 1, 1, 0x59414808, 0x53205345, 0x54, 0, 0}); // HAYES ST
    for (auto i : {1u, 3u, 4u, 5u, dir + 8 + 32 * 64 + 32})
        w[i] += 8;
    for (uint32_t i = page + 8; i <= page + 8 + 256; ++i)
        w[i] += 8;
    BayStreets named(w);
    check(named.name(0) == "HAYES ST" && named.name(1).empty(), "name table");
    named.nearby({24, 11}, 0, ids);
    check(ids.size() == 1 && ids[0] == 0, "relocated page");
    rejects(3, ~0u);
    rejects(dir, 0);          // missing extension identifier
    rejects(dir + 1, 65536u); // oversized name table
    rejects(dir + 2, 2);      // invalid name
    rejects(dir + 2, 65537u); // nonzero unused index
    rejects(dir + 3, 20);     // invalid length
    rejects(dir + 4, 0);      // embedded NUL
    rejects(dir + 7, 1);      // bad padding
}
} // namespace

int main(int argc, char** argv) {
    fixture();
    BayStreets streets;
    if (argc == 2)
        streets.load(std::filesystem::path(argv[1]) / "bay.streets.bin");
    if (!streets.size())
        return 0; // optional map pack
    std::vector<uint32_t> ids;
    uint32_t junctions = 0, labels = 0;
    for (uint32_t i = 0; i < streets.size(); ++i) {
        auto s = streets[i];
        labels += !streets.name(i).empty();
        junctions += (s.junctionA > 0) + (s.junctionB > 0);
        Point mid{.5f * (s.a.x + s.b.x), .5f * (s.a.z + s.b.z)};
        if (std::max(std::abs(mid.x), std::abs(mid.z)) >= bayExtent * .5)
            continue;
        streets.nearby(mid, 0, ids);
        check(std::is_sorted(ids.begin(), ids.end()) && std::binary_search(ids.begin(), ids.end(), i),
              "segment missing at midpoint");
    }
    check(streets.size() > 50000 && junctions > 10000, "Bay map coverage");
    std::cout << streets.size() << " streets, " << junctions << " junction arms, " << labels << " labels\n";
}
