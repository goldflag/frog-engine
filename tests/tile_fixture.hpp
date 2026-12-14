#pragma once
#include "tile_io.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace test_tiles {
using namespace frog;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
using Bytes = std::vector<uint8_t>;
using Clock = std::chrono::steady_clock;

inline void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}

struct Scratch {
    fs::path path =
        fs::temp_directory_path() / ("frog-tiles-" + std::to_string(Clock::now().time_since_epoch().count()));
    Scratch() { require(fs::create_directory(path), "test directory creation"); }
    ~Scratch() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

template <class Predicate> void waitFor(Predicate done, const char* what, std::chrono::seconds timeout = 4s) {
    auto end = Clock::now() + timeout;
    while (!done()) {
        require(Clock::now() < end, what);
        std::this_thread::sleep_for(1ms);
    }
}

inline fs::path path(const fs::path& root, TileKey key) {
    return root / std::to_string(key.z) / std::to_string(key.x) / (std::to_string(key.y) + ".frog");
}

inline void write(const fs::path& target, const Bytes& bytes) {
    fs::create_directories(target.parent_path());
    std::ofstream out(target, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
    require(out.good(), "fixture write");
}

// Self-contained 256-square test rasters. JPEG uses one uniform grey component and
// two one-symbol Huffman tables. Indexed Terrarium PNG contains 1234.5 m and -10 m.
inline Bytes fixture(TileKey key, bool indexedPhoto = false) {
    Bytes jpg{0xff, 0xd8, 0xff, 0xdb, 0, 67, 0};
    jpg.insert(jpg.end(), 64, 1);
    jpg.insert(jpg.end(), {0xff, 0xc0, 0, 11, 8, 1, 0, 1, 0, 1, 1, 17, 0, 0xff, 0xc4, 0, 38});
    for (uint8_t id : {0, 16}) {
        jpg.insert(jpg.end(), {id, 1});
        jpg.insert(jpg.end(), 16, 0);
    }
    jpg.insert(jpg.end(), {0xff, 0xda, 0, 8, 1, 1, 0, 0, 63, 0});
    jpg.insert(jpg.end(), 256, 0);
    jpg.insert(jpg.end(), {0xff, 0xd9});
    constexpr uint8_t png[]{
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
        0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x03, 0x00, 0x00, 0x00, 0x66, 0xbc, 0x3a,
        0x25, 0x00, 0x00, 0x00, 0x06, 0x50, 0x4c, 0x54, 0x45, 0x84, 0xd2, 0x80, 0x7f, 0xf6, 0x00, 0x23,
        0x61, 0x1c, 0x55, 0x00, 0x00, 0x00, 0x34, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0xed, 0xca, 0xa1,
        0x01, 0x00, 0x00, 0x0c, 0x02, 0x20, 0xff, 0x7f, 0x7a, 0xeb, 0x5e, 0x60, 0x80, 0x4c, 0x52, 0xae,
        0x44, 0x10, 0x04, 0x41, 0x10, 0x04, 0x41, 0x10, 0x04, 0x41, 0x10, 0x04, 0x41, 0x10, 0x04, 0x41,
        0x10, 0x04, 0x41, 0x10, 0x04, 0x41, 0x10, 0x04, 0x61, 0x3b, 0x3c, 0x02, 0xf8, 0xf0, 0xe2, 0xfd,
        0x34, 0x27, 0xdd, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};
    if (indexedPhoto)
        jpg.assign(std::begin(png), std::end(png));
    Bytes bytes{'F', 'G', '0', '1'};
    uint32_t hash = 2166136261u;
    for (auto b : jpg)
        hash = (hash ^ b) * 16777619u;
    for (auto b : png)
        hash = (hash ^ b) * 16777619u;
    for (uint32_t v : {uint32_t(key.z), uint32_t(key.x), uint32_t(key.y), uint32_t(jpg.size()),
                       uint32_t(sizeof(png)), hash})
        for (int i = 0; i < 4; ++i)
            bytes.push_back(uint8_t(v >> (8 * i)));
    bytes.insert(bytes.end(), jpg.begin(), jpg.end());
    bytes.insert(bytes.end(), std::begin(png), std::end(png));
    return bytes;
}

} // namespace test_tiles
