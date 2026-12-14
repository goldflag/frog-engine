#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <vector>

namespace frog {
inline constexpr int coastSide = 2048;
inline constexpr size_t coastBytes = coastSide * coastSide * 4;
inline constexpr int surveySide = 1024;
inline constexpr double surveyX = -7552., surveyZ = 1280., surveySpan = 512., surveyTop = 32.;
inline constexpr size_t surveyValues = surveySide * surveySide * 4;
std::vector<uint16_t> coastalSurvey(const std::filesystem::path& folder);
double surveyHeight(std::span<const uint16_t>, double east, double south, double ground);
struct Shore {
    float distance, depth, exposure;
};
// East and south in Bay chart metres. Depth is relative to the nominal
// water plane. Positive distance is seaward.
Shore shoreAt(std::span<const uint8_t> coast, double east, double south);
std::vector<uint8_t> coastalMap(const std::filesystem::path& folder, std::span<uint16_t> heights);
} // namespace frog
