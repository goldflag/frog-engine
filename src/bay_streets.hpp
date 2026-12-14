#pragma once
#include "district.hpp"
#include <algorithm>
#include <bit>
#include <fstream>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace frog {

struct BayStreet {
    enum Kind : uint32_t {
        Service,
        Minor,
        Tertiary,
        Secondary,
        Primary,
        Trunk,
        Motorway,
        Track,
        Busway,
        Rail,
        Transit
    };
    Point a, b;                 // metres east and south on the Bay chart
    float half, along;          // half-width and longitudinal phase at a, in metres
    float junctionA, junctionB; // distance to the end of the intersection from each endpoint, or zero
    uint32_t seed, kind;
    bool oneWay, closed;
};

// Immutable prefix of binding 35. Both CPU and GPU see the same segments
// and the same spatial index. The original BC5 road bake remains sufficient
// for a map pack without this file. See tools/bay_streets.py.
class BayStreets {
    static constexpr uint32_t magic = 0x31545342, header = 8, stride = 5;
    static constexpr uint32_t namesMagic = 0x314d414e, nameWords = 5;
    static constexpr uint32_t cells = 1024, side = 16, directories = cells / side, pitch = 24;
    static constexpr uint32_t maxBytes = 8 * 1024 * 1024;
    static_assert(cells * pitch == bayExtent);
    std::vector<uint32_t> data;

    void validate() const {
        auto fail = [] { throw std::runtime_error("Invalid Bay street catalog"); };
        if (data.size() < header || data.size() > maxBytes / 4 || data[0] != magic ||
            data[1] != data.size() || data[2] > (data.size() - header) / stride ||
            data[3] < header + stride * data[2] || data[3] > data.size() ||
            data[4] != data[3] + directories * directories || data[5] < data[4] || data[5] > data.size() ||
            data[6] != pitch || data[7] != side)
            fail();
        uint32_t names = header + stride * size();
        if (names < data[3]) {
            // Optional NAM1 section. Each pair of segments shares a
            // word of 1-based indices. Zero denotes an uncertain match.
            if (names + 2 > data[3] || data[names] != namesMagic)
                fail();
            uint32_t count = data[names + 1], records = names + 2 + (size() + 1) / 2;
            if (!count || count > 65535 || records + count * nameWords != data[3])
                fail();
            for (uint32_t i = names + 2; i < records; ++i)
                if ((data[i] & 65535u) > count || (data[i] >> 16u) > count)
                    fail();
            if ((size() & 1u) && (data[records - 1] >> 16u))
                fail();
            for (uint32_t i = records; i < data[3]; i += nameWords) {
                auto label = reinterpret_cast<const unsigned char*>(data.data() + i);
                if (!label[0] || label[0] >= nameWords * 4)
                    fail();
                for (uint32_t j = 1; j < nameWords * 4; ++j)
                    if (j <= label[0] ? label[j] < 32 || label[j] > 126 : label[j] != 0)
                        fail();
            }
        }
        uint32_t next = data[4], begin = data[5];
        for (uint32_t block = data[3]; block < data[4]; ++block) {
            uint32_t table = data[block];
            if (!table)
                continue;
            if (table != next || table + side * side >= data[5] || data[table] != begin)
                fail();
            for (uint32_t i = table + 1; i <= table + side * side; ++i) {
                if (data[i] < begin || data[i] > data.size() || data[i] - begin > 256)
                    fail();
                begin = data[i];
            }
            next += side * side + 1;
        }
        if (begin != data.size() || next != data[5])
            fail();
        for (uint32_t i = data[5]; i < data.size(); ++i)
            if (data[i] >= size())
                fail();
        for (uint32_t i = 0; i < size(); ++i) {
            auto line = (*this)[i];
            if (line.kind > BayStreet::Transit || !(line.half >= 1.f && line.half <= 8.f) ||
                std::max({std::abs(line.a.x), std::abs(line.a.z), std::abs(line.b.x), std::abs(line.b.z)}) >
                    15000.f ||
                (line.a.x == line.b.x && line.a.z == line.b.z))
                fail();
        }
    }

  public:
    BayStreets() = default;
    explicit BayStreets(std::vector<uint32_t> words) : data(std::move(words)) { validate(); }
    void load(const std::filesystem::path& path) {
        if (!std::filesystem::exists(path)) {
            data.clear();
            return;
        }
        auto bytes = std::filesystem::file_size(path);
        if (!bytes || bytes % 4 || bytes > maxBytes)
            throw std::runtime_error("Invalid Bay street catalog size");
        std::vector<uint32_t> words(size_t(bytes / 4));
        std::ifstream file(path, std::ios::binary);
        if (!file.read(reinterpret_cast<char*>(words.data()), std::streamsize(bytes)))
            throw std::runtime_error("Truncated Bay street catalog");
        *this = BayStreets(std::move(words));
    }
    std::span<const uint32_t> words() const { return data; }
    uint32_t size() const { return data.empty() ? 0 : data[2]; }
    // Uppercase lettering for road signs and sidewalk impressions. The
    // returned view points into the immutable upload until the next load.
    std::string_view name(uint32_t id) const {
        uint32_t names = header + stride * size();
        if (id >= size() || names == data[3])
            return {};
        uint32_t index = (data[names + 2 + id / 2] >> (16 * (id % 2))) & 65535u;
        if (!index)
            return {};
        uint32_t word = names + 2 + (size() + 1) / 2 + nameWords * (index - 1);
        return {reinterpret_cast<const char*>(data.data() + word) + 1, data[word] & 255u};
    }
    BayStreet operator[](uint32_t id) const {
        const uint32_t* line = data.data() + header + stride * id;
        Point a{float(std::bit_cast<int32_t>(line[0])) / 32, float(std::bit_cast<int32_t>(line[1])) / 32};
        Point b{a.x + float(int16_t(line[2])) / 32, a.z + float(int16_t(line[2] >> 16)) / 32};
        return {a,
                b,
                float(line[3] & 255) * .1f,
                float(line[3] >> 16) / 64,
                float(line[4] & 255) * .1f,
                float((line[4] >> 8) & 255) * .1f,
                line[4] >> 16,
                (line[3] >> 8) & 15,
                (line[3] & 4096) != 0,
                (line[3] & 8192) != 0};
    }

    // Conservative candidates, sorted and unique. Reuse the caller's
    // vector to avoid per-frame allocations while crossing a block.
    void nearby(Point center, float range, std::vector<uint32_t>& ids) const {
        ids.clear();
        if (data.empty() || range < 0 || !std::isfinite(range) || !std::isfinite(center.x) ||
            !std::isfinite(center.z))
            return;
        auto cell = [](float p) {
            return int(std::clamp(std::floor(p / float(pitch) + cells * .5f), -1.f, float(cells)));
        };
        for (int z = std::max(0, cell(center.z - range));
             z <= std::min(int(cells) - 1, cell(center.z + range)); ++z) {
            for (int x = std::max(0, cell(center.x - range));
                 x <= std::min(int(cells) - 1, cell(center.x + range)); ++x) {
                uint32_t page = data[data[3] + z / side * directories + x / side];
                if (!page)
                    continue;
                uint32_t slot = page + z % side * side + x % side;
                ids.insert(ids.end(), data.begin() + data[slot], data.begin() + data[slot + 1]);
            }
        }
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    }
};
} // namespace frog
