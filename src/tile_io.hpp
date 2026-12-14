#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace frog {

// Web Mercator XYZ tiles, north to south. Base levels 6–15, regional surveys through 20, vectors at 10, 12,
// 13 and 14.
enum class TileLayer { Base, Aerial, Elevation };
struct TileKey {
    int z, x, y;
    TileLayer layer{TileLayer::Base};
    bool operator==(const TileKey&) const = default;
};

struct TilePixels {
    static constexpr int unitsPerMetre = 6; // R16_UNORM, shared with shaders/pages.glsl
    static constexpr int seaLevel = 2048; // Bias on bathymetric pages. See shaders/pages.glsl.
    TileKey key;
    std::vector<uint8_t> rgba;     // sRGB imagery, alpha holds terrain confidence when masked
    std::vector<uint16_t> heights; // Base land uses sixths of a metre, regional DEMs use eighths.

    bool masked{};
    bool coastalSurvey{}; // Includes pages whose alpha is still needed for confidence.
    bool opticalDepth{}; // Estimated from sand reflectance, not a sounding.
    bool bathymetry{}; // Mutually exclusive with masked. Alpha is survey coverage.
    double surfaceMetres(double sample) const {
        if (key.layer == TileLayer::Elevation)
            return sample / 8.;
        double height = sample - (bathymetry ? seaLevel : 0);
        return height > 0 ? height / unitsPerMetre : 0.;
    }
    void maskCoastalFill(std::span<const uint8_t> terrarium);
    double confidence(double u, double v) const;
    void repairElevationSpikes(std::span<const uint8_t> terrarium = {});
};

struct TileIoStats {
    int queued{}, active{}, ready{};
    uint64_t hits{}, downloads{}, failures{}, bytes{};
};

template <typename Payload> class TileReader {
  public:
    explicit TileReader(std::filesystem::path cache, bool online, uint64_t diskBudget = 1024ull << 20,
                        std::filesystem::path seed = {});
    ~TileReader();

    // Replace the working set, most urgent first. Pass an empty span to cancel remaining work.
    void request(std::span<const TileKey> missing);
    std::optional<Payload> pop();
    TileIoStats stats() const;
    bool hasRadiance() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
struct VectorTile;
using TileIO = TileReader<TilePixels>;
using VectorIO = TileReader<VectorTile>;
} // namespace frog
