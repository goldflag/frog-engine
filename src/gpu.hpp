#pragma once
#include "tiles.hpp"
#include "hud.hpp"
#include <filesystem>
#include <memory>
#include <iosfwd>
#include <span>
#include <string>

struct SDL_Window;

namespace frog {
class CityStream;
std::vector<uint16_t> loadHeights(const std::filesystem::path&, const std::string& id);

struct Size {
    uint32_t width{}, height{};
};
struct SceneStats {
    uint32_t buildings{}, full{}, trees{}, casters{}, triangles{}, overflows{}, cars{}, boats{}, people{};
};
struct DrawTime {
    double gpuMs{-1}, waitMs{};
    bool drawn{};
};

class Gpu {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    Gpu(SDL_Window* window, Size, Terrain, const std::filesystem::path& data,
        const std::filesystem::path& shaders, bool vsync, bool validation, unsigned msaa = 0,
        bool traffic = true, bool trees = true, bool pick = false, CityStream* cities = nullptr);
    ~Gpu();
    bool temporalEnabled() const;
    void restartHistory();
    void resize(Size);
    Size size() const;
    double memoryMiB() const;
    SceneStats objects() const;
    SceneStats peaks() const;
    const ObjectLayer* objectLayer() const;
    void reload();
    std::vector<double> idle();
    void preload(const TileSet* tiles);
    DrawTime draw(const Frame&, std::span<const Patch>, std::span<const HudVertex>,
                  const std::filesystem::path& capture, const TileSet* tiles = nullptr,
                  std::ostream* raw = nullptr);
};
} // namespace frog
