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
std::vector<uint16_t> loadHeights(const std::filesystem::path&, const std::string& id);

struct Size {
    uint32_t width{}, height{};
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
        const std::filesystem::path& shaders, bool vsync, bool validation);
    ~Gpu();
    void resize(Size);
    Size size() const;
    double memoryMiB() const;
    void reload();
    std::vector<double> idle();
    DrawTime draw(const Frame&, std::span<const Patch>, std::span<const HudVertex>,
                  const std::filesystem::path& capture, const TileSet* tiles = nullptr,
                  std::ostream* raw = nullptr);
};
} // namespace frog
