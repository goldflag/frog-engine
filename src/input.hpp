#pragma once

#include "flight.hpp"
#include "gpu.hpp"
#include "places.hpp"
#include <SDL3/SDL.h>

namespace frog {
struct Finder {
    Places places;
    bool open{};
    std::optional<Place> destination;
    bool handle(SDL_Window*, Flight&, SDL_Event&);
};
Size drawable(SDL_Window*);
bool poll(SDL_Window*, Flight&, Gpu&, std::filesystem::path& shot, const std::filesystem::path& captures,
          Finder&);
} // namespace frog
