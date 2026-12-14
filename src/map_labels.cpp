#include "map_labels.hpp"
#include <algorithm>

namespace frog {
namespace {
constexpr double localRange = 150000.;

// Most of a ray from orbit is in empty space. Walk back from the pin,
// concentrating samples on the nearby terrain that can hide it.
bool hidden(Terrain terrain, Vec3 anchor, Vec3 toEye, double range) {
    if (range > localRange)
        return false;
    for (int i = 1; i <= 8; ++i) {
        double t = i * i / 81.;
        auto at = geographic(anchor + toEye * t);
        if (at.alt > maxRelief)
            break;
        if (at.alt < terrain.surface(at, range * (1. - t)))
            return true;
    }
    return false;
}
} // namespace

std::span<const MapLabel> MapLabels::project(Places& index, const Camera& cam, Terrain terrain, float width,
                                             float height) {
    if (!(width > 0 && height > 0 && cam.fov > 0. && cam.fov < 180. * rad))
        return {};
    index.load();
    const auto forward = cam.forward(), right = cam.right(), up = cam.up();
    const double slope = std::tan(.5 * cam.fov), aspect = double(width) / height;
    const double focal = .5 * height / slope;
    // Approximate vertical coverage in metres. Zoom lenses get the same
    // density and landmark thresholds as moving the camera closer.
    const double span = 2. * slope * std::max(1., length(cam.eye) - radius);
    const double globe = smooth(5.e6, 12.e6, span);
    const double regional = smooth(15000., 180000., span);
    const double density = (6. + 8. * regional - 3. * globe) * std::sqrt(width * height / (1440. * 900.));
    const size_t limit = size_t(std::clamp(std::round(density), 3., double(visible.size())));
    const double spacing = std::clamp(.19 * height, 126., 220.);
    const double limb = .08 + .15 * globe;
    size_t count = 0;
    auto consider = [&](const Places::Site& site, bool landmark) {
        // Signed distance of the eye above the tangent plane at this pin.
        // Leave room at the perspective horizon for a readable anchor.
        const double above = dot(site.normal, cam.eye) - radius;
        if (above <= 0.)
            return;
        Vec3 delta = site.normal * radius - cam.eye;
        const double distance = length(delta);
        if (above < limb * distance)
            return;
        // Inflate the frustum by the terrain shell before the more expensive
        // elevation lookup. This keeps hilltops near the screen edges.
        const double far = dot(delta, forward) + maxRelief;
        if (far <= 0. || std::abs(dot(delta, right)) > far * slope * aspect + maxRelief ||
            std::abs(dot(delta, up)) > far * slope + maxRelief)
            return;
        const Place& place = index.records[site.record].place;
        // The saved altitude frames a destination. It describes its scale,
        // never the elevation at which the label should float.
        const double reach = place.target.alt * 10.;
        if (landmark && 2. * slope * (distance - maxRelief) > reach)
            return;
        const Geo at{place.target.lat, place.target.lon};
        const double ground = std::max(0., distance > localRange ? globalHeight(terrain.planet, at)
                                                                 : terrain.surface(at, distance));
        delta = delta + site.normal * ground;
        const double depth = dot(delta, forward), range = length(delta);
        if (depth < 1. || above - ground < limb * range)
            return;
        const double coverage = 2. * slope * range;
        if (landmark ? coverage > reach : coverage < 3000.)
            return;
        double x = .5 * width + focal * dot(delta, right) / depth;
        double y = .5 * height - focal * dot(delta, up) / depth;
        if (x < 16. || y < 16. || x > width - 16. || y > height - 16.)
            return;
        for (size_t i = 0; i < count; ++i) {
            const auto& other = visible[i];
            double dx = (x - other.x) / spacing, dy = (y - other.y) / (.62 * spacing);
            if (dx * dx + dy * dy < 1. || place.name == other.place->name)
                return;
        }
        if (!hidden(terrain, cam.eye + delta, delta * -1., range))
            visible[count++] = {&place, float(x), float(y), landmark};
    };
    // Preserve population order while panning. Start with the largest
    // ~235 cities in the default globe view and admit more as we zoom in.
    const size_t cities = size_t(std::min(double(index.cities.size()), 3.e9 / span));
    for (size_t i = 0; i < cities && count < limit; ++i)
        consider(index.cities[i], false);
    for (const auto& sight : index.sights) {
        if (count == limit)
            break;
        consider(sight, true);
    }
    return {visible.data(), count};
}
} // namespace frog
