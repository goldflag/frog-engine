#pragma once
#include "explorer.hpp"
#include "gpu.hpp"
#include <SDL3/SDL.h>

namespace frog {
Size drawable(SDL_Window*);

class Input {
  public:
    Input(SDL_Window*, Flight&, Explorer&);
    bool poll(Gpu&, std::filesystem::path& shot, const std::filesystem::path& captures);
    void advance(double seconds);

  private:
    SDL_Window* window;
    Flight& flight;
    Explorer& ui;
    using Cursor = std::unique_ptr<SDL_Cursor, decltype(&SDL_DestroyCursor)>;
    Cursor hand{nullptr, SDL_DestroyCursor}, text{nullptr, SDL_DestroyCursor},
        move{nullptr, SDL_DestroyCursor};
    bool restart{}, mapDrag{}, dragged{}, looking{};
    double downX{}, downY{}, lastAngle{}, hold{};
    int width{}, height{};
    void show(Panel);
    void activate(const Control&, bool shift);
    void search(const SDL_Event&);
    void point(float, float);
    void mouse(const SDL_Event&);
    void cursor();
    bool key(const SDL_KeyboardEvent&);
    void arrows(double x, double y, bool turn);
    bool map() const { return flight.inMap() || flight.journey.has_value(); }
};
} // namespace frog
