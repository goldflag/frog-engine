#pragma once
#include "world.hpp"
#include "hud.hpp"
#include <filesystem>
#include <memory>
#include <span>

struct SDL_Window;

namespace frog {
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
    Gpu(SDL_Window* window, Size, std::span<const uint16_t> heights, std::span<const uint16_t> detail,
        const std::filesystem::path& data, const std::filesystem::path& shaders, bool vsync, bool validation);
    ~Gpu();
    void resize(Size);
    Size size() const;
    double memoryMiB() const;
    void reload();
    std::vector<double> idle();
    DrawTime draw(const Frame&, std::span<const Patch>, std::span<const HudVertex>,
                  const std::filesystem::path& capture);
};
} // namespace frog
