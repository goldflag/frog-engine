#pragma once
#include "world.hpp"

namespace frog {
struct Journey {
    Camera start, finish;
    Vec3 first, along;
    double angle, apex, rise, traverse, duration;
    double startHour, hourDelta, elapsed{};
};

struct Flight {
    Terrain terrain;
    Camera cam{};
    std::optional<Globe> globe;
    std::optional<Orbit> orbit;
    std::optional<Journey> journey;
    std::optional<double> fov;
    int view{}, debug{};
    double time{}, hour{}, worldTime{};
    bool paused{};
    bool autoplay{}, showHud{true}, help{}, cycle{}, clouds{true};
    double speed = 190, speedReadout{};
    Vec3 velocity{};

    explicit Flight(Terrain chart, int presetId = 5, double elapsed = 0);
    void preset(int id, double elapsed = 0);
    void chapter(bool next);
    void overhead();
    void flyTo(Geo at, bool daylight = true);
    const Camera& tileCamera() const;
    void limitArrival(double altitude);
    void toggleOrbit();
    void toggleAutoplay();
    void zoom(double degrees);
    void drag(double dx, double dy, double u, double v, double ratio, bool tilt);
    void click(double u, double v, double ratio, bool twice);
    void scroll(double u, double v, double ratio, double amount);
    void tick(double dt, Vec3 movement, bool boost);
    double localTime() const;
    void setLocalTime(double);

  private:
    bool centerTarget{};
    void travel(double dt);
    bool focus(double x, double y, double aspect);
    void release();
};
} // namespace frog
