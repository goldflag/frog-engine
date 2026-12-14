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
    scriptedClock = false;
    hour = wrapHour(h - (geographic(cam.eye).lon - centerLon) / 15.);
    if (journey)
        journey->localHour = wrapHour(h);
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
    tilted.reset();
    rotation.reset();
    entry.reset();
    centerTarget = false;
    groundHeight.reset();
}
void Flight::setWeather(Weather w,bool instant,std::optional<WeatherState> report) {
    scriptedSky=false;
    transition=instant?0.:2.5;
    Frame current{};
    sky.apply(current,worldTime);
    sky={instant?w:sky.closest(),w,instant?1.:0.};
    sky.observation=report;
    if(!instant){
        sky.start=weatherState(current);
        sky.offset=current.advection;
    }
}
void Flight::cycleWeather(){
    observations=false;
    auto current=transition>0.?sky.to:sky.closest();
    setWeather(Weather((int(current)+1)%int(Weather::Count)),false);
    clouds=true;
}
void Flight::poseAt(double seconds){
    time=seconds;
    if(view>=firstCityView){
        auto shot=worldFlight(view,time);
        cam=shot.camera;
        if(scriptedClock)hour=wrapHour(shot.hour);
        if(scriptedSky)sky=shot.sky;
    }else cam=tour(view,time);
    if(fov)cam.fov=*fov;
    cam.constrain(terrain);
}
void Flight::preset(int id, double elapsed) {
    constexpr double hours[] = {
        16.75 - (bayLon - centerLon) / 15., 17., 7.4, 14.5, 18.9, 16.6, 16.6, 14.5, 20.75,
        16.7 - (138.727 - centerLon) / 15.};
    static_assert(std::size(hours)==firstCityView);
    release();
    fov.reset();
    view = id;
    worldTime = elapsed;
    scriptedClock=scriptedSky=view>=firstCityView;
    transition=0.;
    if(!scriptedClock){
        hour=wrapHour(hours[id]);
        sky={};
    }
    cycle = false;
    poseAt(elapsed);
    autoplay = view != 5;
    velocity = {};
    speedReadout = 0;
    if (view == 5)
        globe.emplace(cam);
}
void Flight::chapter(bool next) {
    auto stops=chapters(view);
    if(stops.empty())return;
    double now=chapterTime(view,time);
    double target = !next && now<=1. && view==worldView ? stops.back().second : 0.;
    for (auto& c : stops) {
        if (next && c.second > now + .1) {
            target = c.second;
            break;
        }
        if (!next && c.second < now - 1.)
            target = c.second;
    }
    bool hold = paused;
    release();
    worldTime = target;
    paused = hold;
    autoplay = !hold;
    poseAt(target);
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
bool Flight::inMap() const {
    return globe || tilted;
}
MapAnchor* Flight::pointer() {
    if (globe)
        return &*globe;
    return tilted ? &*tilted : nullptr;
}
Camera& Flight::mapCamera() {
    return entry ? entry->map : cam;
}
double Flight::mapTilt() const {
    return 90. + (tilted ? orbit->pitch : cam.pitch) / rad;
}
void Flight::look(double dx, double dy) {
    const auto eyeHeight = groundHeight;
    release();
    groundHeight = eyeHeight;
    velocity = {};
    const double rate = .003 * cam.fov / (55 * rad);
    cam.yaw = std::remainder(cam.yaw + dx * rate, 360. * rad);
    cam.pitch = std::clamp(cam.pitch - dy * rate, -90. * rad, 90. * rad);
}
void Flight::explore() {
    if (inMap())
        return;
    // Read the actual pose. The flight orbit can lift the camera to
    // clear terrain, leaving its nominal range and pitch out of date.
    auto hit = Orbit::pick(cam, terrain, 0., 0., 1., orbit && orbit->object);
    release();
    velocity = {};
    auto above = cam;
    above.constrain(terrain);
    bool lift = length(above.eye - cam.eye) > .01;
    if (hit && hit->range > 1. && !lift &&
        (hit->object || std::abs(cam.pitch + 90 * rad) > 1.e-8 || std::abs(cam.yaw) > 1.e-8)) {
        orbit = hit;
        orbit->goal = orbit->range;
        tilted.emplace();
        return;
    }
    // Looking into the sky has no sensible pivot. Keep the eye over the
    // same location and ease the gaze down. From street level, rise off
    // the ground gently instead of stepping to the flight clearance.
    above.yaw = 0.;
    above.pitch = -90. * rad;
    globe.emplace(above);
    if (!hit || lift)
        entry = Entry{cam, above};
}
void Flight::stopMap() {
    if (journey)
        explore();
    if (entry) {
        // Stop even a mid-air handoff without snapping to vertical.
        release();
        return;
    }
    rotation.reset();
    centerTarget = false;
    if (globe)
        globe->goal = globe->altitude;
    if (tilted)
        orbit->goal = orbit->range;
}
void Flight::pivot() {
    explore();
    centerTarget = false;
    rotation.reset();
    if (tilted && !tilted->anchor)
        return;
    auto& pose = mapCamera();
    auto hit = Orbit::pick(pose, terrain, 0., 0., 1., false);
    if (!hit || hit->range < .01) {
        auto vertical = pose;
        vertical.pitch = -90. * rad;
        vertical.constrain(terrain);
        hit = Orbit::pick(vertical, terrain, 0., 0., 1., false);
    }
    if (!hit)
        return;
    // A tilt or compass correction starts at the point currently seen
    // in the centre, even if the last drag used an off-centre anchor.
    if (globe) {
        double floor = geographic(hit->focus).alt;
        hit->goal = std::clamp(globe->goal - floor, 16., maxAltitude);
    } else {
        hit->goal = std::clamp(hit->range * orbit->goal / orbit->range, 16., maxAltitude);
    }
    globe.reset();
    orbit = hit;
    tilted.emplace();
}
void Flight::resetMap(bool north, bool topDown) {
    explore();
    if (!tilted && (!north || std::abs(mapCamera().yaw) < 1.e-10))
        return;
    pivot();
    if (!tilted)
        return;
    double yaw = std::remainder(orbit->yaw, 360. * rad);
    rotation = Rotation{yaw, orbit->pitch, north ? 0. : yaw, topDown ? -90. * rad : orbit->pitch};
}
void Flight::toggle3D() {
    explore();
    bool flatten = rotation ? rotation->endPitch > -89. * rad : tilted && mapTilt() > 1.;
    pivot();
    if (tilted)
        rotation = Rotation{orbit->yaw, orbit->pitch, orbit->yaw, (flatten ? -90. : -40.) * rad};
}
void Flight::mapTurn(double yawDegrees, double tiltDegrees) {
    pivot();
    if (!tilted)
        return;
    orbit->yaw = std::remainder(orbit->yaw + yawDegrees * rad, 360. * rad);
    // A transferred tour can already be closer to the horizon.
    if (tiltDegrees != 0.)
        orbit->pitch =
            std::clamp(orbit->pitch + tiltDegrees * rad, -90. * rad, std::max(-7. * rad, orbit->pitch));
    updateMap(0.);
}
void Flight::grab(double x, double y, double aspect) {
    if (tilted)
        rotation.reset();
    centerTarget = false;
    auto& p = *pointer();
    p.grab(mapCamera(), terrain, x, y, aspect);
    if (tilted && p.anchor)
        orbit->rebase(mapCamera(), *p.anchor);
}
void Flight::mapPan(double x, double y, double aspect) {
    explore();
    grab(0., 0., aspect);
    pointer()->move(-2. * x, -2. * y, aspect);
    updateMap(0.);
}
void Flight::mapZoom(double steps, double u, double v, double aspect) {
    explore();
    centerTarget = false;
    if (globe) {
        globe->zoom(mapCamera(), terrain, u, v, aspect, steps * (std::log(2.) / Globe::wheelGain));
    } else {
        if (u != 0. || v != 0.)
            grab(u, v, aspect);
        else if (tilted->anchor)
            pivot();
        double minimum = std::min(orbit->range, 20. / std::max(.1, -std::sin(orbit->pitch)));
        orbit->goal = std::clamp(orbit->goal * std::exp2(-steps), minimum, maxAltitude);
    }
}
void Flight::updateMap(double dt) {
    auto& p = *pointer();
    if (centerTarget) {
        p.x *= std::exp(-dt * 10.);
        p.y *= std::exp(-dt * 10.);
        if (std::hypot(p.x, p.y) < 1.e-6) {
            p.x = p.y = 0.;
            centerTarget = false;
        }
    }
    auto& pose = mapCamera();
    if (globe)
        globe->apply(pose, terrain, dt);
    if (rotation) {
        auto& r = *rotation;
        double mix = smooth(0., .40, r.elapsed += dt);
        orbit->yaw = std::lerp(r.yaw, r.endYaw, mix);
        orbit->pitch = std::lerp(r.pitch, r.endPitch, mix);
        if (mix == 1.)
            rotation.reset();
    }
    if (tilted) {
        orbit->applyMap(pose, terrain, *tilted, dt);
        if (!rotation && !tilted->anchor && !orbit->object && std::abs(orbit->yaw) < 1.e-10 &&
            orbit->pitch == -90. * rad) {
            globe.emplace(pose);
            globe->goal += orbit->goal - orbit->range;
            orbit.reset();
            tilted.reset();
        }
    }
    if (entry) {
        // During the brief transfer a second gesture is already applied to
        // the map camera, never to a ray which still points into the sky.
        auto& from = entry->from;
        double mix = smooth(0., .40, entry->elapsed += dt);
        cam = pose;
        cam.eye =
            unit(from.eye * (1. - mix) + pose.eye * mix) * std::lerp(length(from.eye), length(pose.eye), mix);
        cam.pitch = std::lerp(from.pitch, pose.pitch, mix);
        cam.yaw = pose.yaw + (1. - mix) * std::remainder(from.yaw - pose.yaw, 360 * rad);
        if (mix == 1.)
            entry.reset();
    }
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
    double h0 = std::max(1., geographic(cam.eye).alt), h1 = std::max(1., geographic(destination.eye).alt);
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
    double h0 = std::max(1., geographic(path.start.eye).alt),
           h1 = std::max(1., geographic(path.finish.eye).alt);
    double climb = smooth(0., path.rise + .35 * path.traverse, t);
    double descend = smooth(path.rise + .65 * path.traverse, path.duration, t);
    double h = std::lerp(std::log(h0), std::log(path.apex), climb);
    h = std::exp(std::lerp(h, std::log(h1), descend));
    double rotate = smooth(0., std::min(path.duration, path.rise + .85), t);
    cam = {radial * (radius + h), std::remainder(path.start.yaw, 360 * rad) * (1. - rotate),
           std::lerp(path.start.pitch, path.finish.pitch, rotate),
           std::lerp(path.start.fov, path.finish.fov, rotate)};
    if (path.localHour)
        setLocalTime(*path.localHour);
    else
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
    if (orbit && !tilted) {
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
void Flight::walk(double height) {
    bool leaving = groundHeight.has_value();
    release();
    velocity = {};
    if(!leaving){
        groundHeight = std::clamp(height, .8, 1000.);
        if (std::abs(cam.pitch) > 82. * rad)
            cam.pitch = 0.;
    }
    followTerrain();
}
void Flight::followTerrain() {
    if (!groundHeight) {
        cam.constrain(terrain);
        return;
    }
    // Re-evaluate after a streamed page arrives, even on a paused still.
    // AGL is relative to the terrain, not the roofs of rendered buildings.
    auto g = geographic(cam.eye);
    cam.eye = position(g.lat, g.lon, terrain.surface(g) + *groundHeight);
    cam.pitch = std::clamp(cam.pitch, -90. * rad, 90. * rad);
}
void Flight::zoom(double degrees) {
    if (journey)
        overhead();
    fov = std::clamp(degrees, 6., 100.) * rad;
    cam.fov = *fov;
    if (entry)
        entry->map.fov = *fov;
    if (auto* p = pointer())
        p->anchor.reset();
}
void Flight::click(double u, double v, double ratio, bool twice) {
    if (journey)
        explore();
    if (inMap()) {
        grab(u, v, ratio);
        centerTarget = twice && pointer()->anchor.has_value();
        if (centerTarget) {
            if (globe) {
                double ground = globe->anchor->alt;
                globe->goal = ground + std::max(20., (globe->altitude - ground) * .29);
            } else
                orbit->goal = std::max(20., orbit->range * .29);
        }
    } else if (twice)
        focus(u, v, ratio);
}
void Flight::drag(double dx, double dy, double u, double v, double ratio, bool tilt) {
    if (journey)
        explore();
    if (inMap() && tilt) {
        mapTurn(-dx * .005 / rad, dy * .005 / rad);
        return;
    }
    if (auto* p = pointer()) {
        centerTarget = false;
        if (!p->anchor) {
            // Space outside the disc has no fixed grab point. Move the
            // centre by the incremental drag until the next press.
            mapPan(.5 * (p->x - u), .5 * (p->y - v), ratio);
            p = pointer();
            p->anchor.reset();
        }
        p->move(u, v, ratio);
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
        explore();
    if (inMap())
        mapZoom(amount * (Globe::wheelGain / std::log(2.)), u, v, ratio);
    else if (orbit)
        orbit->scroll(amount);
    else if (groundHeight)
        walkingSpeed = std::clamp(walkingSpeed * std::exp(.13 * amount), .15, 35.);
    else
        speed = std::clamp(speed * std::exp(.13 * amount), 1., 5000.);
}
void Flight::tick(double dt, Vec3 movement, bool boost) {
    auto previous = cam.eye;
    if (length(movement) > 0 && !groundHeight)
        release();
    if (journey)
        travel(dt);
    else if (inMap())
        updateMap(dt);
    else if (orbit)
        orbit->apply(cam, terrain, dt);
    else if (autoplay) {
        poseAt(time+dt);
        if (view == 7 && time >= traverseSeconds)
            autoplay = false;
        velocity = {};
    } else if (groundHeight) {
        // The walking direction is horizontal even while looking straight
        // up a facade. Diagonal input has the same speed as forward input.
        auto axes = tangent(geographic(cam.eye));
        Vec3 forward = axes.east * std::sin(cam.yaw) - axes.south * std::cos(cam.yaw);
        Vec3 wanted = unit(forward * movement.z + cam.right() * movement.x);
        double pace = walkingSpeed * (boost ? 4. : 1.);
        velocity = velocity + (wanted * pace - velocity) * (1. - std::exp(-dt * 14.));
        cam.eye = cam.eye + velocity * dt;
        *groundHeight = std::clamp(*groundHeight + dt * movement.y * pace, .8, 1000.);
        followTerrain();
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
    if(transition>0.) {
        Frame before{},after{};
        sky.apply(before,worldTime);
        transition=std::max(0.,transition-dt);
        sky.fraction=1.-smooth(0.,2.5,transition);
        sky.apply(after,worldTime);
        // Trapezoidal wind integration. A paused sky can still change
        // density while maintaining its exact position in the world.
        float midpoint = float(worldTime - (paused ? 0. : .5 * dt));
        sky.offset.x += (before.wind.x - after.wind.x) * midpoint;
        sky.offset.y += (before.wind.y - after.wind.y) * midpoint;
        if (!transition)
            sky.start.reset();
    }
    if (cycle) {
        // A running day continues even while the search camera interpolates its sky.
        if (journey && journey->localHour)
            journey->localHour = wrapHour(*journey->localHour + dt * .35);
        else if (journey)
            journey->startHour = wrapHour(journey->startHour + dt * .35);
        hour = wrapHour(hour + dt * .35);
    }
    speedReadout = dt > 0 ? length(cam.eye - previous) / dt : 0;
}
} // namespace frog
