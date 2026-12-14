#include "relief.hpp"
#include <algorithm>
#include <cmath>

namespace frog {
namespace {
float randomValue(uint32_t h) {
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    h *= 0x846ca68bu;
    h ^= h >> 16u;
    return float(h & 65535u) * (1.f / 65535.f) - .5f;
}
uint8_t pack(float f) {
    return uint8_t(std::clamp(127.5f + 127.f * f, 0.f, 255.f) + .5f);
}
} // namespace
// Repeatable rock grain with derivatives in the plane of the texture. Keep
// the octaves in one filterable image so small features fade with distance.
std::vector<uint8_t> rockRelief() {
    struct Field {
        float value{}, dx{}, dy{};
    };
    std::vector<Field> map(reliefSide * reliefSide);
    for (int grid = 16; grid <= reliefSide / 2; grid *= 2) {
        std::vector<float> cells(grid * grid);
        for (unsigned i = 0; i < cells.size(); ++i)
            cells[i] = randomValue(i + unsigned(grid) * 13337u);
        int step = reliefSide / grid;
        float gain = grid <= 64 ? .78f : .54f;
        for (int y = 0; y < reliefSide; ++y) {
            int j = y / step;
            float ty = ((y % step) + .5f) / step;
            float v = ty * ty * (3 - 2 * ty);
            auto upper = &cells[j * grid];
            auto lower = &cells[((j + 1) % grid) * grid];
            for (int x = 0; x < reliefSide; ++x) {
                int i = x / step, k = (i + 1) % grid;
                float tx = ((x % step) + .5f) / step;
                float u = tx * tx * (3 - 2 * tx);
                auto west = upper[i] + v * (lower[i] - upper[i]);
                auto east = upper[k] + v * (lower[k] - upper[k]);
                float value = west + u * (east - west);
                float dx = (east - west) * (6 * tx * (1 - tx));
                float dy = (lower[i] - upper[i] + u * (lower[k] - upper[k] - lower[i] + upper[i])) *
                           (6 * ty * (1 - ty));
                auto& texel = map[y * reliefSide + x];
                texel.value += gain * value;
                texel.dx += gain * dx;
                texel.dy += gain * dy;
            }
        }
    }
    std::vector<uint8_t> rgba;
    rgba.reserve(4 * map.size());
    for (auto p : map) {
        rgba.push_back(pack(p.value * 1.5f));
        rgba.push_back(pack(p.dx));
        rgba.push_back(pack(p.dy));
        rgba.push_back(255);
    }
    return rgba;
}
} // namespace frog
