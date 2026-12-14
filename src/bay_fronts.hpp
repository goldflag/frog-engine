#pragma once
#include "district.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>

namespace frog::bay {

// Level zero of bay.roads.bin, at the same pixel centres as bay.glsl. A
// patch holds 4 x 4 BC5 blocks. Skip empty patches over the sea and hills
// instead of retaining a second 64 MiB texture for occasional curb queries.
class RoadMap {
    using Patch = std::array<uint8_t, 256>;
    std::vector<uint32_t> index;
    std::deque<Patch> patches;
    int side{};

    // BC4_UNORM has two interpolation modes. Six bytes select 16 values.
    static float component(const uint8_t* block, int i) {
        unsigned bit = 3u * unsigned(i), j = 2u + bit / 8u;
        unsigned pair = block[j];
        if (j < 7)
            pair |= unsigned(block[j + 1]) << 8;
        unsigned k = (pair >> (bit % 8)) & 7;
        if (k < 2)
            return float(block[k]);
        unsigned span = block[0] > block[1] ? 7 : 5;
        if (k > span)
            return k == 7 ? 255.f : 0.f;
        return (float(span + 1 - k) * block[0] + float(k - 1) * block[1]) / float(span);
    }
    Point texel(int x, int z) const {
        if (x < 0 || z < 0 || x >= side || z >= side)
            return {};
        auto id = index[(z / 16) * (side / 16) + x / 16];
        if (!id)
            return {};
        auto* data = patches[id - 1].data() + (z / 4 % 4) * 64 + (x / 4 % 4) * 16;
        int i = (z % 4) * 4 + x % 4;
        return {component(data, i), component(data + 8, i)};
    }

  public:
    void assign(std::span<const uint8_t> bc5, uint32_t pixels) {
        index.clear();
        patches.clear();
        side = 0;
        if (!pixels || pixels > 8192 || pixels % 16 || bc5.size() < size_t(pixels) * pixels)
            return;
        side = int(pixels);
        uint32_t span = pixels / 16;
        index.resize(span * span);
        // The encoder represents a blank channel by sixteen copies of
        // endpoint 1. A literal zero block has the same decoded value.
        constexpr std::array<uint8_t, 8> blank{0, 0, 73, 146, 36, 73, 146, 36}, zero{};
        for (uint32_t z = 0; z < span; ++z)
            for (uint32_t x = 0; x < span; ++x) {
                const auto* first = bc5.data() + z * 16 * pixels + x * 64;
                bool active = false;
                for (unsigned row = 0; row < 4 && !active; ++row)
                    for (unsigned c = 0; c < 64; c += 8) {
                        const auto* p = first + row * 4 * pixels + c;
                        if (std::memcmp(p, blank.data(), 8) && std::memcmp(p, zero.data(), 8)) {
                            active = true;
                            break;
                        }
                    }
                if (!active)
                    continue;
                auto& patch = patches.emplace_back();
                for (unsigned row = 0; row < 4; ++row)
                    std::memcpy(patch.data() + row * 64, first + row * 4 * pixels, 64);
                index[z * span + x] = uint32_t(patches.size());
            }
    }
    bool empty() const { return patches.empty(); }

    struct Sample {
        float curb{12.8f}; // positive outside the carriageway
        float half{};      // road half-width in metres
    };
    Sample operator()(Point q) const {
        if (empty() || !(std::abs(q.x) <= bayExtent && std::abs(q.z) <= bayExtent))
            return {};
        float u = q.x / 3.f + .5f * float(side - 1), v = q.z / 3.f + .5f * float(side - 1);
        int i = int(std::floor(u)), j = int(std::floor(v));
        auto lerp = [](Point a, Point b, float t) {
            return Point{a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t};
        };
        auto row = [&](int r) { return lerp(texel(i, r), texel(i + 1, r), u - i); };
        auto at = lerp(row(j), row(j + 1), v - j);
        return {12.8f - .1f * at.x, .1f * at.z};
    }
};

// The six adjoining Queen Anne houses at 710–720 Steiner face the park.
// Restrict their treatment to matching, west-facing lots on that row.
inline int steiner(Point p, Point t, float width) {
    if (t.z > -.96f || width < 5.8f || width > 7.3f)
        return -1;
    float offset = p.z - 1848.9f;
    int house = int(std::round(offset / 6.98f));
    if (house < 0 || house > 5 || std::abs(p.x - 12.2f - .16f * offset) > 1.7f ||
        std::abs(offset - house * 6.98f) > 1.75f)
        return -1;
    return house;
}

// Approximate axes of neighbourhood shopping streets, measured in the
// baked chart against SF Planning's zoning districts. These supply a use
// hint where an entire mixed-use block is classified as residential.
// A facade must still face a real, unobstructed street at this location.
inline bool shops(Point street, Point along) {
    struct Route {
        Point a, b;
    };
    constexpr Route routes[]{
        {{960, 2750}, {1110, 4990}},    // Valencia
        {{1160, 2820}, {1310, 5020}},   // Mission
        {{2460, 4440}, {1370, 4525}},   // 24th, Mission
        {{-355, 4675}, {455, 4610}},    // 24th, Noe Valley
        {{-190, 3370}, {-160, 3810}},   // Castro
        {{-350, 3585}, {110, 3545}},    // 18th
        {{-225, 3410}, {3160, 35}},     // Market
        {{-900, 2505}, {-1780, 2645}},  // Upper Haight
        {{310, 2310}, {45, 2350}},      // Lower Haight
        {{-540, 1230}, {-350, 2440}},   // Divisadero
        {{-135, 75}, {130, 1735}},      // Fillmore
        {{440, 1970}, {1070, 1870}},    // Hayes
        {{-1310, 1225}, {-4800, 1460}}, // Geary
        {{-2300, 1080}, {-3400, 1160}}, // Inner Clement
        {{-3950, 1185}, {-4760, 1230}}, // Outer Clement
        {{-2415, 1725}, {-2850, 1765}}, // Inner Balboa
        {{-5250, 1900}, {-5800, 1930}}, // Outer Balboa
        {{-2600, 3195}, {-4590, 3315}}, // Irving
        {{-3790, 4305}, {-5095, 4385}}, // Noriega
        {{-3130, 5520}, {-5330, 5640}}, // Taraval
        {{-2810, 5790}, {-3260, 6190}}, // West Portal
        {{-1510, 7850}, {-2805, 7450}}, // Ocean
        {{945, -730}, {1210, 1285}},    // Polk
        {{710, -605}, {-370, -430}},    // Union
        {{2195, -565}, {1590, -1200}},  // Columbus
        {{2610, -580}, {2255, -545}},   // Broadway
        {{-1170, 530}, {-1825, 640}},   // Sacramento
        {{2180, 1855}, {1810, 2205}},   // Folsom
        {{1735, 6020}, {1210, 5950}},   // Cortland
        {{2385, 6720}, {2745, 7750}},   // San Bruno
    };
    for (auto [a, b] : routes) {
        float x = b.x - a.x, z = b.z - a.z;
        float dx = street.x - a.x, dz = street.z - a.z;
        float d2 = x * x + z * z, u = dx * x + dz * z, v = dx * z - dz * x;
        float alignment = along.x * x + along.z * z;
        if (u >= 0 && u <= d2 && v * v < 36.f * 36.f * d2 && alignment * alignment > .84f * d2)
            return true;
    }
    return false;
}
} // namespace frog::bay
