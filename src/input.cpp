#include "input.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <stdexcept>

namespace frog {
namespace fs = std::filesystem;
Size drawable(SDL_Window* win) {
    int w{}, h{};
    SDL_GetWindowSizeInPixels(win, &w, &h);
    return {uint32_t(std::max(0, w)), uint32_t(std::max(0, h))};
}
bool Finder::handle(SDL_Window* window, Flight& flight, SDL_Event& ev) {
    if (!open) {
        if (ev.type != SDL_EVENT_KEY_DOWN || ev.key.repeat || ev.key.key != SDLK_F)
            return false;
        if (!SDL_StartTextInput(window))
            throw std::runtime_error(SDL_GetError());
        places.edit("");
        flight.help = false;
        open = true;
        return true;
    }
    auto close = [&] {
        SDL_StopTextInput(window);
        open = false;
    };
    auto go = [&](bool keepSun) {
        if (const auto* p = places.current()) {
            destination = *p;
            flight.flyTo(p->target, !keepSun);
            close();
        }
    };
    if (ev.type == SDL_EVENT_TEXT_INPUT && ev.text.text)
        places.append(ev.text.text);
    if (ev.type == SDL_EVENT_KEY_DOWN) {
        auto mod = ev.key.mod;
        auto key = ev.key.key;
        bool command = (mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) != 0;
        if (key == SDLK_ESCAPE)
            close();
        else if (key == SDLK_BACKSPACE) {
            if (command)
                places.edit("");
            else
                places.erase();
        } else if (key == SDLK_UP)
            places.step(-1);
        else if (key == SDLK_DOWN)
            places.step(1);
        else if (key == SDLK_RETURN || key == SDLK_KP_ENTER)
            go(mod & SDL_KMOD_SHIFT);
        else if (command && key == SDLK_V && !ev.key.repeat) {
            char* text = SDL_GetClipboardText();
            if (text) {
                places.append(text);
                SDL_free(text);
            }
        }
    }
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT) {
        int w{}, h{};
        if (SDL_GetWindowSize(window, &w, &h) && w && h) {
            auto size = drawable(window);
            int row = searchRow(size.width, size.height, ev.button.x * size.width / w,
                                ev.button.y * size.height / h);
            if (row >= 0 && size_t(row) < places.results().size()) {
                places.step(row - places.index());
                go(SDL_GetModState() & SDL_KMOD_SHIFT);
            }
        }
    }
    return true;
}
bool poll(SDL_Window* window, Flight& flight, Gpu& gpu, fs::path& shot, const fs::path& captures,
          Finder& finder) {
    SDL_Event ev;
    bool resize = false;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            return false;
        if (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
            resize = true;
        if (finder.handle(window, flight, ev))
            continue;
        if (ev.type == SDL_EVENT_MOUSE_MOTION || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            ev.type == SDL_EVENT_MOUSE_WHEEL || ev.type == SDL_EVENT_PINCH_UPDATE) {
            int w{}, h{};
            if (!SDL_GetWindowSize(window, &w, &h) || !w || !h)
                continue;
            double ratio = double(w) / h;
            auto x = [&](double u) { return 2. * u / w - 1.; };
            auto y = [&](double v) { return 2. * v / h - 1.; };
            if (ev.type == SDL_EVENT_MOUSE_MOTION &&
                ev.motion.state & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK)) {
                bool tilt = (ev.motion.state & SDL_BUTTON_RMASK) || (SDL_GetModState() & SDL_KMOD_CTRL);
                flight.drag(ev.motion.xrel, ev.motion.yrel, x(ev.motion.x), y(ev.motion.y), ratio, tilt);
            }
            if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT)
                flight.click(x(ev.button.x), y(ev.button.y), ratio, ev.button.clicks == 2);
            if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
                double amount = ev.wheel.y * (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1);
                flight.scroll(x(ev.wheel.mouse_x), y(ev.wheel.mouse_y), ratio, amount);
            }
            if (ev.type == SDL_EVENT_PINCH_UPDATE && ev.pinch.scale > 0) {
                float u{}, v{};
                SDL_GetMouseState(&u, &v);
                flight.scroll(x(u), y(v), ratio, std::log(ev.pinch.scale) * 8.);
            }
        }
        if (ev.type != SDL_EVENT_KEY_DOWN || ev.key.repeat)
            continue;
        auto key = ev.key.key;
        if (key >= SDLK_0 && key <= SDLK_9) {
            flight.preset(int(key - SDLK_0));
            gpu.restartHistory();
            continue;
        }
        switch (key) {
        case SDLK_LEFT:
        case SDLK_RIGHT:
            if (flight.view == 0) {
                flight.chapter(key == SDLK_RIGHT);
                gpu.restartHistory();
            }
            break;
        case SDLK_ESCAPE:
            return false;
        case SDLK_G:
            flight.overhead();
            break;
        case SDLK_C:
            flight.clouds = !flight.clouds;
            break;
        case SDLK_O:
            flight.toggleOrbit();
            break;
        case SDLK_SPACE:
            flight.toggleAutoplay();
            break;
        case SDLK_H:
            flight.help = !flight.help;
            flight.showHud = true;
            break;
        case SDLK_TAB:
            flight.showHud = !flight.showHud;
            flight.help = false;
            break;
        case SDLK_L:
            flight.debug = (flight.debug + 1) % 4;
            break;
        case SDLK_EQUALS:
        case SDLK_KP_PLUS:
            flight.zoom(flight.cam.fov / rad - 5);
            break;
        case SDLK_MINUS:
        case SDLK_KP_MINUS:
            flight.zoom(flight.cam.fov / rad + 5);
            break;
        case SDLK_T:
            flight.cycle = !flight.cycle;
            break;
        case SDLK_LEFTBRACKET:
        case SDLK_RIGHTBRACKET:
            flight.cycle = false;
            flight.hour = std::fmod(flight.hour + (key == SDLK_LEFTBRACKET ? 23.75 : .25), 24.);
            break;
        case SDLK_F5:
            try {
                gpu.reload();
                std::puts("Reloaded SPIR-V");
            } catch (const std::exception& e) {
                std::fprintf(stderr, "%s\n", e.what());
            }
            break;
        case SDLK_F12:
            shot = captures /
                   ("earth-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) +
                    ".png");
            break;
        default:
            break;
        }
    }
    if (resize)
        gpu.resize(drawable(window));
    return true;
}
} // namespace frog
