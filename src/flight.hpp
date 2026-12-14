#pragma once
#include "world.hpp"
#include "world_flight.hpp"

namespace frog {
struct Journey {
    Camera start, finish;
    Vec3 first, along;
    double angle, apex, rise, traverse, duration;
    double startHour, hourDelta, elapsed{};
    std::optional<double> localHour;
};

struct Flight {
    Terrain terrain;
    Camera cam{};
    std::optional<Globe> globe;
    std::optional<Orbit> orbit;
    std::optional<Journey> journey;
    std::optional<double> fov;
    std::optional<double> groundHeight;
    double walkingSpeed = 1.55;
    int view{}, debug{};
    Conditions sky;
    bool scriptedClock{}, scriptedSky{}, observations{};
    double time{}, hour{}, worldTime{};
    bool paused{};
    bool autoplay{}, showHud{true}, cycle{}, clouds{true};
    double speed = 190, speedReadout{};
    Vec3 velocity{};

    explicit Flight(Terrain chart, int presetId = 5, double elapsed = 0);
    void preset(int id, double elapsed = 0);
    void chapter(bool next);
    void setWeather(Weather w, bool instant = true, std::optional<WeatherState> report = {});
    void cycleWeather();
    void overhead();
    void flyTo(Geo at, bool daylight = true);
    const Camera& tileCamera() const;
    void limitArrival(double altitude);
    void toggleOrbit();
    void walk(double height = 1.7);
    void followTerrain();
    void toggleAutoplay();
    void zoom(double degrees);
    bool inMap() const;
    void explore();
    void look(double dx, double dy);
    void stopMap();
    double mapTilt() const;
    void resetMap(bool north, bool topDown);
    void toggle3D();
    // One positive step halves the viewing distance. Pan in fractions
    // of the viewport, turn in degrees, positive to face east or tilt up.
    void mapZoom(double steps, double u = 0., double v = 0., double aspect = 1.);
    void mapPan(double x, double y, double aspect);
    void mapTurn(double yawDegrees, double tiltDegrees);
    void drag(double dx, double dy, double u, double v, double ratio, bool tilt);
    void click(double u, double v, double ratio, bool twice);
    void scroll(double u, double v, double ratio, double amount);
    void tick(double dt, Vec3 movement, bool boost);
    double localTime() const;
    void setLocalTime(double);

  private:
    // A map orbit pans and zooms about the pointer. An explicitly picked
    // object orbit keeps the object centred through every mouse motion.
    std::optional<MapAnchor> tilted;
    struct Rotation {
        double yaw, pitch, endYaw, endPitch, elapsed{};
    };
    std::optional<Rotation> rotation;
    struct Entry {
        Camera from, map;
        double elapsed{};
    };
    std::optional<Entry> entry;
    bool centerTarget{};
    double transition{};
    void poseAt(double seconds);
    void travel(double dt);
    bool focus(double x, double y, double aspect);
    MapAnchor* pointer();
    Camera& mapCamera();
    void pivot();
    void updateMap(double dt);
    void grab(double x, double y, double aspect);
    void release();
};
} // namespace frog
