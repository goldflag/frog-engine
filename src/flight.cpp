#include "flight.hpp"
#include "bay_flight.hpp"
#include <algorithm>

namespace frog {
namespace {
double wrapHour(double h) {
    return h - 24. * std::floor(h / 24.);
}
} // namespace
double Flight::localTime() const {
    return wrapHour(hour + (geographic(cam.eye).lon - centerLon) / 15.);
}
void Flight::setLocalTime(double h) {
    hour = wrapHour(h - (geographic(cam.eye).lon - centerLon) / 15.);
}
Flight::Flight(Terrain chart, int id, double elapsed) : terrain(chart) {
    preset(id, elapsed);
}
void Flight::release() {
    autoplay = false;
    paused = false;
    orbit.reset();
    globe.reset();
    journey.reset();
    centerTarget = false;
}
void Flight::preset(int id, double elapsed) {
    constexpr double hours[] = {
        16.75 - (bayLon - centerLon) / 15., 17., 7.4, 14.5, 18.9, 16.6, 16.6, 14.5, 20.75,
        16.7 - (138.727 - centerLon) / 15.};
    static_assert(std::size(hours) == lastView + 1);
    release();
    fov.reset();
    view = id;
    time = worldTime = elapsed;
    hour = wrapHour(hours[id]);
    cycle = false;
    cam = tour(view, time);
    cam.constrain(terrain);
    autoplay = view != 5;
    velocity = {};
    speedReadout = 0;
    if (view == 5)
        globe.emplace(cam);
}
void Flight::chapter(bool next) {
    if (view != 0)
        return;
    double target = 0;
    for (auto& c : bayChapters) {
        if (next && c.second > time + .1) {
            target = c.second;
            break;
        }
        if (!next && c.second < time - 1.)
            target = c.second;
    }
    bool hold = paused;
    release();
    time = worldTime = target;
    paused = hold;
    autoplay = !hold;
    cam = tour(view, time);
    if (fov)
        cam.fov = *fov;
    cam.constrain(terrain);
    velocity = {};
    speedReadout = 0;
}
void Flight::overhead() {
    release();
    velocity = {};
    cam.pitch = -90. * rad;
    cam.yaw = 0.;
    globe.emplace(cam);
}
void Flight::flyTo(Geo at, bool daylight) {
    release();
    velocity = {};
    fov.reset();
    cycle = false;
    Camera destination{position(at.lat, at.lon, at.alt), 0., -90. * rad, 50. * rad};
    destination.constrain(terrain);
    Vec3 first = unit(cam.eye), last = unit(destination.eye);
    double cosine = std::clamp(dot(first, last), -1., 1.);
    Vec3 along = last - first * cosine;
    double angle = std::atan2(length(along), cosine);
    // An exact antipode admits many equal arcs. Use local east to pick one
    // without dividing by sin(pi). Near the date line take the short arc.
    along = length(along) > 1.e-10 ? unit(along) : tangent(geographic(cam.eye)).east;
    double h0 = geographic(cam.eye).alt, h1 = geographic(destination.eye).alt;
    double apex = std::max({h0, h1, std::min(15900000., angle * radius * 1.1)});
    double rise = std::log(apex / h0) * .31;
    double cross = 1.0 + angle * .65;
    double fall = std::log(apex / h1) * .34;
    double delta = daylight ? std::remainder(14.5 - hour - (at.lon - centerLon) / 15., 24.) : 0.;
    journey =
        Journey{cam, destination, first, along, angle, apex, rise, cross, rise + cross + fall, hour, delta};
}
const Camera& Flight::tileCamera() const {
    // Skip requests for countries passing beneath us. Use the time aloft
    // to warm the destination while retaining coverage during takeoff.
    if (!journey)
        return cam;
    return journey->elapsed < journey->rise * .65 ? journey->start : journey->finish;
}
void Flight::limitArrival(double altitude) {
    if (!journey)
        return;
    // Only change the endpoint while still in the cruise phase. Arrivals
    // never jump if a slow source finishes during final approach.
    auto& j = *journey;
    if (j.elapsed < j.rise + .25 * j.traverse || j.elapsed >= j.rise + .65 * j.traverse)
        return;
    j.finish.eye = unit(j.finish.eye) * (radius + altitude);
}
void Flight::travel(double dt) {
    auto& path = *journey;
    double t = path.elapsed = std::min(path.elapsed + dt, path.duration);
    double horizontal = smooth(.52 * path.rise, std::lerp(path.rise + path.traverse, path.duration, .48), t);
    double a = path.angle * horizontal;
    auto radial = path.first * std::cos(a) + path.along * std::sin(a);
    double h0 = geographic(path.start.eye).alt, h1 = geographic(path.finish.eye).alt;
    double climb = smooth(0., path.rise + .35 * path.traverse, t);
    double descend = smooth(path.rise + .65 * path.traverse, path.duration, t);
    double h = std::lerp(std::log(h0), std::log(path.apex), climb);
    h = std::exp(std::lerp(h, std::log(h1), descend));
    double rotate = smooth(0., std::min(path.duration, path.rise + .85), t);
    cam = {radial * (radius + h), std::remainder(path.start.yaw, 360 * rad) * (1. - rotate),
           std::lerp(path.start.pitch, path.finish.pitch, rotate),
           std::lerp(path.start.fov, path.finish.fov, rotate)};
    hour = wrapHour(path.startHour + smooth(0., path.duration, t) * path.hourDelta);
    if (t >= path.duration) {
        cam = path.finish;
        cam.constrain(terrain);
        overhead();
    } else
        cam.constrain(terrain);
}
bool Flight::focus(double x, double y, double aspect) {
    auto hit = Orbit::pick(cam, terrain, x, y, aspect);
    if (!hit)
        return false;
    release();
    orbit = hit;
    velocity = {};
    orbit->apply(cam, terrain, 0);
    return true;
}
void Flight::toggleOrbit() {
    if (orbit) {
        orbit.reset();
        return;
    }
    if (focus(0, 0, 1) || focus(0, .8, 1))
        return;
    overhead();
    focus(0, 0, 1);
}
void Flight::toggleAutoplay() {
    if (journey) {
        overhead();
        return;
    }
    if (view == 5) {
        preset(6);
        return;
    }
    bool was = autoplay;
    release();
    if (!was && view == 7 && time >= traverseSeconds)
        time = 0;
    autoplay = !was;
    paused = was;
}
void Flight::zoom(double degrees) {
    if (journey)
        overhead();
    fov = std::clamp(degrees, 20., 100.) * rad;
    cam.fov = *fov;
    if (globe)
        globe->anchor.reset();
}
void Flight::click(double u, double v, double ratio, bool twice) {
    if (journey)
        overhead();
    if (globe) {
        globe->grab(cam, terrain, u, v, ratio);
        centerTarget = twice && globe->anchor.has_value();
        if (centerTarget) {
            double ground = globe->anchor->alt;
            globe->goal = ground + std::max(20., (globe->altitude - ground) * .29);
        }
    } else if (twice)
        focus(u, v, ratio);
}
void Flight::drag(double dx, double dy, double u, double v, double ratio, bool tilt) {
    if (journey)
        overhead();
    if (globe && tilt)
        toggleOrbit();
    if (globe) {
        centerTarget = false;
        if (globe->anchor)
            globe->move(u, v, ratio);
        else {
            auto g = geographic(cam.eye);
            double step = std::min(.30, globe->altitude * .00000012);
            cam.eye = position(std::clamp(g.lat + step * dy, -89.999, 89.999), g.lon - step * dx, g.alt);
        }
        return;
    }
    autoplay = false;
    if (orbit) {
        orbit->drag(dx, dy);
        return;
    }
    const double rate = .003 * cam.fov / (55 * rad);
    cam.yaw += dx * rate;
    cam.pitch -= dy * rate;
}
void Flight::scroll(double u, double v, double ratio, double amount) {
    if (journey)
        overhead();
    if (globe) {
        centerTarget = false;
        globe->zoom(cam, terrain, u, v, ratio, amount);
    } else if (orbit)
        orbit->scroll(amount);
    else
        speed = std::clamp(speed * std::exp(.13 * amount), 1., 5000.);
}
void Flight::tick(double dt, Vec3 movement, bool boost) {
    auto previous = cam.eye;
    if (length(movement) > 0)
        release();
    if (journey)
        travel(dt);
    else if (globe) {
        if (centerTarget) {
            globe->x *= std::exp(-dt * 10.);
            globe->y *= std::exp(-dt * 10.);
            if (std::hypot(globe->x, globe->y) < 1.e-5)
                centerTarget = false;
        }
        globe->apply(cam, terrain, dt);
    } else if (orbit)
        orbit->apply(cam, terrain, dt);
    else if (autoplay) {
        time += dt;
        cam = tour(view, time);
        if (view == 7 && time >= traverseSeconds)
            autoplay = false;
        if (fov)
            cam.fov = *fov;
        cam.constrain(terrain);
        velocity = {};
    } else {
        Vec3 radial = unit(cam.eye);
        auto wanted = unit(cam.forward() * movement.z + cam.right() * movement.x + radial * movement.y);
        double scale = std::max(1., geographic(cam.eye).alt / 27000.);
        double rate = std::min(1400000., speed * scale * (boost ? 6. : 1.));
        velocity = velocity + (wanted * rate - velocity) * (1. - std::exp(-dt * 9.));
        // Tangential motion follows the surface without gaining altitude from
        // the chord integration error of a long straight step.
        Vec3 delta = velocity * dt;
        cam.eye = unit(cam.eye + delta) * (length(cam.eye) + dot(delta, radial));
        cam.constrain(terrain);
    }
    // Keep traffic and water moving when the pilot leaves the scripted
    // path. A deliberate pause freezes the simulation for inspection.
    if (!paused)
        worldTime += dt;
    if (cycle)
        hour = wrapHour(hour + dt * .35);
    speedReadout = dt > 0 ? length(cam.eye - previous) / dt : 0;
}
} // namespace frog
