#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <vector>

namespace frog::bay {
// Both optional Bay packs use a dense array in source order. Check the
// FNV-1a fingerprint of the unmodified source records before associating
// a hint. Absent, truncated or stale packs retain the original behaviour.
inline std::vector<uint8_t> decodeProfile(std::istream& file, uint32_t magic,
                                          std::span<const std::byte> source, size_t count, size_t bytes) {
    if (!file.seekg(0, std::ios::end) || file.tellg() != std::streamoff(bytes + 12))
        return {};
    file.seekg(0);
    uint32_t header[3]{};
    if (!file.read(reinterpret_cast<char*>(header), sizeof(header)) || header[0] != magic ||
        header[1] != count)
        return {};
    uint32_t fingerprint = 2166136261u;
    for (auto byte : source)
        fingerprint = (fingerprint ^ uint32_t(byte)) * 16777619u;
    if (fingerprint != header[2])
        return {};
    std::vector<uint8_t> result(bytes);
    if (!file.read(reinterpret_cast<char*>(result.data()), std::streamsize(bytes)))
        return {};
    return result;
}

inline std::vector<uint8_t> readProfile(const std::filesystem::path& path, uint32_t magic,
                                        std::span<const std::byte> source, size_t count, size_t bytes) {
    std::ifstream file(path, std::ios::binary);
    return decodeProfile(file, magic, source, count, bytes);
}
} // namespace frog::bay
