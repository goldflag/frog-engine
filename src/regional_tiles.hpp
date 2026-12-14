#pragma once
#include "tile_io.hpp"
#include "world.hpp"
#include <string>
#include <vector>

namespace frog {
// Imagery uses 256-pixel XYZ pages. A 512-pixel DEM covers the same
// footprint at one zoom lower for a given ground sample spacing.
constexpr int aerialMin = 14, aerialMax = 20, reliefMin = 13, reliefMax = 17;
constexpr int reliefWidth = 512, reliefPixels = reliefWidth * reliefWidth;
constexpr int aerialLevels = aerialMax - aerialMin + 1, reliefLevels = reliefMax - reliefMin + 1;
constexpr int aerialSlots = 72, reliefSlots = 56;
enum class SurveySource { None, Swiss, Naip, NewYork, US };
SurveySource surveySource(TileKey);
std::string aerialPath(TileKey, SurveySource);
std::vector<TileKey> selectRegional(const Camera&, int width, int height, double ground, bool hasBay);
int regionalIndex(TileKey);
} // namespace frog
