#include "input.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <stdexcept>

namespace frog {
namespace fs = std::filesystem;
Size drawable(SDL_Window* win) {
    int w{}, h{};
    SDL_GetWindowSizeInPixels(win, &w, &h);
    return {uint32_t(std::max(0, w)), uint32_t(std::max(0, h))};
}

Input::Input(SDL_Window* w, Flight& f, Explorer& e) : window(w), flight(f), ui(e) {
    if (window) {
        hand.reset(SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER));
        text.reset(SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_TEXT));
        move.reset(SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_MOVE));
        SDL_GetWindowSize(window, &width, &height);
        ui.density = SDL_GetWindowPixelDensity(window);
    }
}

void Input::show(Panel panel) {
    if (ui.searching() && panel != Panel::Search)
        SDL_StopTextInput(window);
    if (!ui.searching() && panel == Panel::Search) {
        if (!SDL_StartTextInput(window))
            throw std::runtime_error(SDL_GetError());
        ui.places.edit("");
    }
    if (panel != Panel::None) {
        flight.showHud = true;
        ui.hint = false;
    }
    ui.panel = panel;
    ui.hoverTime = 0;
}

void Input::activate(const Control& c, bool shift) {
    auto toggle = [&](Panel p) { show(ui.panel == p ? Panel::None : p); };
    auto& env = ui.env;
    switch (c.action) {
    case Action::Close:
        show(Panel::None);
        break;
    case Action::Search:
        if (!ui.searching())
            show(Panel::Search);
        break;
    case Action::ClearSearch:
        ui.places.edit("");
        break;
    case Action::Result:
        if (ui.searching() && size_t(c.index) < ui.places.results().size()) {
            ui.go(flight, ui.places.results()[c.index], shift);
            show(Panel::None);
        }
        break;
    case Action::Label:
        if (c.place) {
            ui.go(flight, *c.place, shift);
            show(Panel::None);
        }
        break;
    case Action::Labels:
        ui.labels = !ui.labels;
        break;
    case Action::Tours:
        toggle(Panel::Tours);
        break;
    case Action::Preset:
        show(Panel::None);
        looking = false;
        ui.preset(flight, c.index);
        restart = true;
        break;
    case Action::Back:
        flight.explore();
        show(Panel::None);
        break;
    case Action::Chapter:
        flight.chapter(c.index > 0);
        restart = true;
        break;
    case Action::Pause:
        flight.toggleAutoplay();
        break;
    case Action::Stop:
        flight.stopMap();
        ui.destination.reset();
        break;
    case Action::Help:
        toggle(Panel::Help);
        break;
    case Action::Diagnostics:
        ui.stats = !ui.stats;
        flight.showHud = true;
        break;
    case Action::Compass:
        flight.resetMap(true, false);
        break;
    case Action::Tilt:
        flight.toggle3D();
        break;
    case Action::Home: {
        // Keep the current weather and selected solar time when re-framing Earth.
        bool homeLight = !env.changedTime;
        bool cycle = flight.cycle;
        flight.flyTo(geographic(tour(5, 0).eye), false);
        auto& path = *flight.journey;
        path.finish = tour(5, 0);
        flight.cycle = cycle;
        if (homeLight)
            path.hourDelta = std::remainder(16.6 - flight.hour, 24.);
        else
            flight.setLocalTime(flight.localTime());
        ui.destination.reset();
        break;
    }
    case Action::Zoom:
        flight.mapZoom(c.index);
        break;
    case Action::Environment:
        toggle(Panel::Environment);
        break;
    case Action::EnvTab:
        ui.envTab = c.index;
        break;
    case Action::Daylight: {
        const double rise = env.sunrise(geographic(flight.cam.eye).lat);
        // At polar latitudes where the sun never crosses the horizon,
        // the panel offers morning and evening in place of sun events.
        double morning = rise > 0. && rise < 12. ? rise : 6.;
        const double times[]{morning, 12., 24. - morning, 0.};
        env.setTime(flight, times[c.index]);
        break;
    }
    case Action::TimeStep:
        env.setTime(flight, flight.localTime() + c.index * .25);
        break;
    case Action::Cycle:
        env.play(flight);
        break;
    case Action::Weather:
        env.selectWeather(flight, c.index);
        break;
    case Action::Clouds:
        flight.clouds = !flight.clouds;
        break;
    case Action::WindAuto:
        env.customWind = false;
        break;
    case Action::AtmosphereAuto:
        env.cover.reset();
        env.fog.reset();
        break;
    case Action::Waves:
        env.waves = !env.waves;
        break;
    case Action::ResetDate:
        env.date.reset();
        break;
    case Action::CopyPoint: {
        char name[64];
        std::snprintf(name, sizeof(name), "%.6f, %.6f", ui.point.lat, ui.point.lon);
        if (SDL_SetClipboardText(name))
            ui.copied = 1.7;
        break;
    }
    case Action::FlyHere: {
        auto g = ui.point;
        double height = geographic(flight.cam.eye).alt;
        g.alt += std::clamp((height - g.alt) * .28, 120., 5200.);
        ui.go(flight, {"Selected point", "", g}, shift);
        show(Panel::None);
        break;
    }
    case Action::GroundHere:
        flight.cam.eye = position(ui.point.lat, ui.point.lon, ui.point.alt + 1.7);
        flight.cam.pitch = 0.;
        flight.walk();
        ui.destination.reset();
        show(Panel::None);
        restart = true;
        break;
    case Action::Lightning:
        env.lightning = !env.lightning;
        break;
    default:
        break;
    }
}

void Input::search(const SDL_Event& ev) {
    auto& p = ui.places;
    if (ev.type == SDL_EVENT_TEXT_INPUT && ev.text.text) {
        p.append(ev.text.text);
        return;
    }
    if (ev.type != SDL_EVENT_KEY_DOWN)
        return;
    auto mod = ev.key.mod;
    bool command = (mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL)) != 0;
    bool shift = mod & SDL_KMOD_SHIFT;
    switch (ev.key.key) {
    case SDLK_ESCAPE:
        show(Panel::None);
        break;
    case SDLK_BACKSPACE:
    case SDLK_DELETE:
        if (command && p.selection().empty())
            p.edit("");
        else
            p.erase(ev.key.key == SDLK_DELETE);
        break;
    case SDLK_HOME:
    case SDLK_END:
    case SDLK_LEFT:
    case SDLK_RIGHT: {
        bool left = ev.key.key == SDLK_LEFT || ev.key.key == SDLK_HOME;
        if (command || ev.key.key == SDLK_HOME || ev.key.key == SDLK_END)
            p.move(left ? 0 : int(p.text().size()), shift);
        else if (!shift && !p.selection().empty())
            p.move(int(left ? std::min(p.cursor(), p.anchor()) : std::max(p.cursor(), p.anchor())));
        else
            p.move(int(p.cursor()) + (left ? -1 : 1), shift);
        break;
    }
    case SDLK_UP:
    case SDLK_DOWN:
        p.step(ev.key.key == SDLK_DOWN ? 1 : -1);
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (!ev.key.repeat)
            activate({Action::Result, {}, p.index()}, mod & SDL_KMOD_SHIFT);
        break;
    case SDLK_A:
        if (command) {
            p.move(0);
            p.move(int(p.text().size()), true);
        }
        break;
    case SDLK_X:
    case SDLK_C:
        if (command && !p.selection().empty()) {
            if (SDL_SetClipboardText(std::string(p.selection()).c_str()) && ev.key.key == SDLK_X)
                p.erase();
        }
        break;
    case SDLK_V:
        if (command && !ev.key.repeat) {
            if (char* tmp = SDL_GetClipboardText()) {
                p.append(tmp);
                SDL_free(tmp);
            }
        }
        break;
    default:
        break;
    }
}

void Input::point(float x, float y) {
    ui.mouseX = x * ui.width / width;
    ui.mouseY = y * ui.height / height;
}

void Input::cursor() {
    auto over = ui.hit(ui.mouseX, ui.mouseY);
    auto* which = over.action == Action::Search                                     ? text.get()
                  : mapDrag                                                         ? move.get()
                  : over.action != Action::None && over.action != Action::PanelBody ? hand.get()
                                                                                    : nullptr;
    if (!which)
        which = SDL_GetDefaultCursor();
    if (which && which != SDL_GetCursor())
        SDL_SetCursor(which);
}

void Input::mouse(const SDL_Event& ev) {
    if (!SDL_GetWindowSize(window, &width, &height) || width <= 0 || height <= 0)
        return;
    const double aspect = double(width) / height;
    const auto mod = SDL_GetModState();
    const bool shift = mod & SDL_KMOD_SHIFT;
#ifdef __APPLE__
    const bool look = mod & SDL_KMOD_GUI;
    const bool controlZoom = mod & SDL_KMOD_CTRL;
#else
    const bool look = mod & SDL_KMOD_CTRL;
    constexpr bool controlZoom = false;
#endif
    auto u = [&](double x) { return 2. * x / width - 1.; };
    auto v = [&](double y) { return 2. * y / height - 1.; };
    float x{}, y{};
    switch (ev.type) {
    case SDL_EVENT_MOUSE_MOTION:
        x = ev.motion.x;
        y = ev.motion.y;
        break;
    case SDL_EVENT_MOUSE_WHEEL:
        x = ev.wheel.mouse_x;
        y = ev.wheel.mouse_y;
        break;
    case SDL_EVENT_PINCH_UPDATE:
        SDL_GetMouseState(&x, &y);
        break;
    default:
        x = ev.button.x;
        y = ev.button.y;
    }
    point(x, y);
    const Control hit = ui.hit(ui.mouseX, ui.mouseY);
    bool onPanel = hit.action != Action::None && hit.action != Action::Label;
    if (ev.type == SDL_EVENT_MOUSE_WHEEL || ev.type == SDL_EVENT_PINCH_UPDATE) {
        if (onPanel || ui.pressed.action != Action::None)
            return;
        if (ui.searching() || ui.panel == Panel::Point)
            show(Panel::None);
        if (flight.autoplay || flight.paused || looking) {
            looking = false;
            flight.explore();
        }
        ui.hint = false;
        if (ev.type == SDL_EVENT_PINCH_UPDATE && ev.pinch.scale > 0) {
            if (map())
                flight.mapZoom(std::log2(ev.pinch.scale), u(x), v(y), aspect);
            else
                flight.scroll(u(x), v(y), aspect, std::log(ev.pinch.scale) * 8.);
        } else if (ev.type == SDL_EVENT_MOUSE_WHEEL) {
            double amount = ev.wheel.y * (ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1. : 1.);
            if (shift && map())
                flight.mapTurn(0., amount * 4.);
            else if (amount)
                flight.scroll(u(x), v(y), aspect, amount);
        }
        return;
    }
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        downX = x;
        downY = y;
        dragged = mapDrag = false;
        ui.pressed = {};
        if (onPanel ||
            (hit.place && !shift && !look && !controlZoom && ev.button.button == SDL_BUTTON_LEFT)) {
            ui.pressed = ev.button.button == SDL_BUTTON_LEFT ? hit : Control{Action::PanelBody};
            if (ui.pressed.action == Action::Label)
                flight.stopMap();
            if (ui.pressed.action == Action::Search && ui.searching())
                ui.places.move(ui.textPosition(ui.mouseX), shift);
            if (ui.pressed.slider())
                ui.env.scrub(flight, ui.pressed, ui.mouseX);
            if (hit.action == Action::Compass)
                lastAngle = std::atan2(ui.mouseY - hit.bounds.cy(), ui.mouseX - hit.bounds.cx());
            return;
        }
        if (ui.panel != Panel::Environment)
            show(Panel::None);
        ui.hint = false;
        if (looking && !look) {
            looking = false;
            flight.explore();
        }
        if (ev.button.button == SDL_BUTTON_LEFT && !look && !controlZoom)
            flight.click(u(x), v(y), aspect, ev.button.clicks == 2);
        return;
    }
    if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        auto c = ui.pressed;
        ui.pressed = {};
        mapDrag = false;
        if (ev.button.button == SDL_BUTTON_RIGHT && !dragged && c.action == Action::None && flight.inMap() &&
            flight.showHud) {
            if (auto hit = Orbit::pick(flight.cam, flight.terrain, u(x), v(y), aspect, false)) {
                flight.stopMap();
                ui.point = geographic(hit->focus);
                ui.pointX = float(x / width);
                ui.pointY = float(y / height);
                ui.copied = 0;
                show(Panel::Point);
            }
        } else if (ev.button.button == SDL_BUTTON_LEFT) {
            if (c.slider())
                ui.env.scrub(flight, c, ui.mouseX);
            else if (c.matches(hit) && !(dragged && c.action == Action::Compass)) {
                if (ui.searching() && c.action != Action::Search && c.action != Action::ClearSearch &&
                    c.action != Action::Result && c.action != Action::PanelBody)
                    show(Panel::None);
                activate(c, shift);
            }
        }
        return;
    }
    if (!(ev.motion.state & (SDL_BUTTON_LMASK | SDL_BUTTON_RMASK | SDL_BUTTON_MMASK)))
        return;
    dragged |= std::hypot(x - downX, y - downY) > 3.;
    auto& c = ui.pressed;
    if (c.action != Action::None) {
        if (c.action == Action::Search && ui.searching() && dragged)
            ui.places.move(ui.textPosition(ui.mouseX), true);
        else if (c.slider())
            ui.env.scrub(flight, c, ui.mouseX);
        else if (c.action == Action::Compass && dragged) {
            float dx = ui.mouseX - c.bounds.cx(), dy = ui.mouseY - c.bounds.cy();
            if (std::hypot(dx, dy) > 5.) {
                double angle = std::atan2(dy, dx);
                flight.mapTurn(std::remainder(lastAngle - angle, 360. * rad) / rad, 0.);
                lastAngle = angle;
            }
        } else if (c.action == Action::Label && dragged) {
            // Text anchors are part of the map. Dragging through one still pans.
            c = {};
            flight.click(u(downX), v(downY), aspect, false);
        }
        if (c.action != Action::None)
            return;
    }
    if (!dragged)
        return;
    if (look && (ev.motion.state & SDL_BUTTON_LMASK)) {
        looking |= map() || flight.autoplay || flight.paused;
        flight.look(ev.motion.xrel, ev.motion.yrel);
        return;
    }
    if (flight.autoplay || flight.paused || looking) {
        looking = false;
        flight.explore();
        flight.click(u(downX), v(downY), aspect, false);
    }
    mapDrag = true;
    bool right = (ev.motion.state & SDL_BUTTON_RMASK) || controlZoom;
    bool turn = (ev.motion.state & SDL_BUTTON_MMASK) || shift;
    if (right && map() && !turn) {
        double steps = -ev.motion.yrel * .012;
        // Ease into a perspective view near the surface. Zooming back
        // out returns to a vertical map. Ordinary pinch/wheel stays level.
        double tilt = std::clamp(flight.mapTilt() + steps * 11., 0., 65.);
        if (steps < 0. || flight.mapTilt() < 65.)
            flight.mapTurn(0., tilt - flight.mapTilt());
        flight.mapZoom(steps, u(downX), v(downY), aspect);
    } else
        flight.drag(ev.motion.xrel, ev.motion.yrel, u(x), v(y), aspect, turn || right);
}

void Input::arrows(double x, double y, bool turn) {
    if (!map() || !height)
        return;
    ui.hint = false;
    if (turn)
        flight.mapTurn(x * 78., y * 54.);
    else
        flight.mapPan(x * .48, y * .48, double(width) / height);
}

void Input::advance(double dt) {
    ui.hoverTime += dt;
    ui.copied = std::max(0., ui.copied - dt);
    if (ui.searching())
        return;
    const bool* keys = SDL_GetKeyboardState(nullptr);
    Vec3 movement = {double(keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A]),
                     double(keys[SDL_SCANCODE_E] - keys[SDL_SCANCODE_Q]),
                     double(keys[SDL_SCANCODE_W] - keys[SDL_SCANCODE_S])};
    bool shift = keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT];
    double x = keys[SDL_SCANCODE_RIGHT] - keys[SDL_SCANCODE_LEFT];
    double y = keys[SDL_SCANCODE_DOWN] - keys[SDL_SCANCODE_UP];
    if (map() && (x || y)) {
        hold += dt;
        if (hold > .1) {
            double rate = SDL_GetModState() & SDL_KMOD_ALT ? dt * .25 : dt;
            arrows(x * rate, y * rate, shift);
        }
    } else
        hold = 0;
    flight.tick(dt, movement, shift);
}

bool Input::key(const SDL_KeyboardEvent& event) {
    auto key = event.key;
    if (ui.panel == Panel::Point && key != SDLK_ESCAPE && key != SDLK_LSHIFT && key != SDLK_RSHIFT)
        show(Panel::None);
    bool shift = event.mod & SDL_KMOD_SHIFT;
    if (event.repeat && key != SDLK_EQUALS && key != SDLK_PLUS && key != SDLK_MINUS && key != SDLK_KP_PLUS &&
        key != SDLK_KP_MINUS && key != SDLK_LEFTBRACKET && key != SDLK_RIGHTBRACKET)
        return true;
    if ((key >= SDLK_F1 && key <= SDLK_F4) || key == SDLK_F6 || key == SDLK_F7 || key == SDLK_J ||
        (key >= SDLK_0 && key <= SDLK_9)) {
        int view = key == SDLK_J    ? worldView
                   : key == SDLK_F7 ? coastView
                   : key == SDLK_F6 ? frontView
                   : key >= SDLK_F1 ? firstCityView + int(key - SDLK_F1)
                                    : int(key - SDLK_0);
        activate({Action::Preset, {}, view}, false);
        return true;
    }
    switch (key) {
    case SDLK_F:
    case SDLK_SLASH:
        show(key == SDLK_SLASH && shift ? Panel::Help : Panel::Search);
        break;
    case SDLK_LEFT:
    case SDLK_RIGHT:
    case SDLK_UP:
    case SDLK_DOWN:
        if (map()) {
            double step = event.mod & SDL_KMOD_ALT ? .02 : .08;
            arrows(((key == SDLK_RIGHT) - (key == SDLK_LEFT)) * step,
                   ((key == SDLK_DOWN) - (key == SDLK_UP)) * step, shift);
        } else if ((key == SDLK_LEFT || key == SDLK_RIGHT) && !chapters(flight.view).empty())
            activate({Action::Chapter, {}, key == SDLK_RIGHT ? 1 : -1}, false);
        break;
    case SDLK_ESCAPE:
        if (ui.panel != Panel::None)
            show(Panel::None);
        else if (flight.journey)
            activate({Action::Stop}, false);
        else if (!flight.showHud)
            flight.showHud = true;
        else
            return false;
        break;
    case SDLK_HOME:
        activate({Action::Home}, false);
        break;
    case SDLK_N:
    case SDLK_U:
    case SDLK_R:
        flight.resetMap(key != SDLK_U, key != SDLK_N);
        break;
    case SDLK_G:
        flight.overhead();
        break;
    case SDLK_M:
        ui.env.selectWeather(flight, flight.observations ? int(flight.sky.closest()) : int(Weather::Count));
        break;
    case SDLK_X:
        flight.walk();
        break;
    case SDLK_V:
        ui.env.cover.reset();
        ui.env.fog.reset();
        flight.cycleWeather();
        break;
    case SDLK_C:
        activate({Action::Clouds}, false);
        break;
    case SDLK_O:
        flight.toggleOrbit();
        break;
    case SDLK_SPACE:
        if (map())
            activate({Action::Stop}, false);
        else
            flight.toggleAutoplay();
        break;
    case SDLK_H:
    case SDLK_QUESTION:
        activate({Action::Help}, false);
        break;
    case SDLK_I:
        activate({Action::Diagnostics}, false);
        break;
    case SDLK_TAB:
        flight.showHud = !flight.showHud;
        show(Panel::None);
        ui.pressed = {};
        break;
    case SDLK_L:
        flight.debug = (flight.debug + 1) % 4;
        break;
    case SDLK_EQUALS:
    case SDLK_PLUS:
    case SDLK_KP_PLUS:
    case SDLK_MINUS:
    case SDLK_KP_MINUS: {
        bool in = key != SDLK_MINUS && key != SDLK_KP_MINUS;
        if (map())
            flight.mapZoom((in ? 1. : -1.) * (event.repeat ? .08 : .75));
        else
            flight.zoom(flight.cam.fov / rad + (in ? -5. : 5.));
        break;
    }
    case SDLK_T:
        ui.env.play(flight);
        break;
    case SDLK_LEFTBRACKET:
    case SDLK_RIGHTBRACKET:
        activate({Action::TimeStep, {}, key == SDLK_LEFTBRACKET ? -1 : 1}, false);
        break;
    default:
        break;
    }
    return true;
}

bool Input::poll(Gpu& gpu, fs::path& shot, const fs::path& captures) {
    SDL_Event ev;
    bool resize = false;
    while (SDL_PollEvent(&ev)) {
        if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
            return false;
        if (ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
            resize = true;
        if (ev.type == SDL_EVENT_WINDOW_FOCUS_LOST) {
            ui.pressed = {};
            mapDrag = false;
            hold = 0;
        }
        if (ev.type == SDL_EVENT_WINDOW_MOUSE_LEAVE || ev.type == SDL_EVENT_WINDOW_FOCUS_LOST)
            ui.mouseX = ui.mouseY = -1;
        if (ev.type == SDL_EVENT_MOUSE_MOTION || ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
            ev.type == SDL_EVENT_MOUSE_BUTTON_UP || ev.type == SDL_EVENT_MOUSE_WHEEL ||
            ev.type == SDL_EVENT_PINCH_UPDATE)
            mouse(ev);
        if (ui.searching() && (ev.type == SDL_EVENT_KEY_DOWN || ev.type == SDL_EVENT_TEXT_INPUT)) {
            search(ev);
            continue;
        }
        if (ev.type != SDL_EVENT_KEY_DOWN)
            continue;
        if (ev.key.key == SDLK_F5 && !ev.key.repeat) {
            try {
                gpu.reload();
                std::puts("Reloaded SPIR-V");
            } catch (const std::exception& e) {
                std::fprintf(stderr, "%s\n", e.what());
            }
        } else if (ev.key.key == SDLK_F12 && !ev.key.repeat) {
            shot = captures /
                   ("earth-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) +
                    ".png");
        } else if (!key(ev.key))
            return false;
    }
    if (resize) {
        gpu.resize(drawable(window));
        ui.density = SDL_GetWindowPixelDensity(window);
    }
    if (restart) {
        gpu.restartHistory();
        restart = false;
    }
    cursor();
    return true;
}
} // namespace frog
