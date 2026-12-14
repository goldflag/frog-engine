#include "bay_flight.hpp"
#include <algorithm>
#include <array>

namespace frog {
namespace {
struct Shot {
    double second;
    Vec3 eye;  // Bay chart east, altitude above sea, south (metres)
    Vec3 lens; // continuous heading, pitch, vertical field of view (degrees)
};

// The centreline runs 118 m west from the south to north tower. Stay inside
// the cables and below the first crossbar of both towers.
constexpr double gateHeading = -5.2773;
constexpr Vec3 gate(double south, double altitude) {
    return {-3944.55 + (south + 2336.62) * (118. / 1277.48), altitude, south};
}
constexpr double entry = 20.;
constexpr double orbitRate = 2.;
constexpr double orbitRadius = 1450.;
constexpr double orbitDiagonal = orbitRadius * .7071067811865475244;
constexpr Vec3 orbitCenter{2910, 355, 110};
constexpr Vec3 lastEye = {orbitCenter.x + orbitDiagonal, orbitCenter.y, orbitCenter.z - orbitDiagonal};
constexpr Vec3 lastLens{-135, -11, 44};
constexpr Vec3 entryVelocity{-105, -90, -105};
constexpr Shot route[]{
    // Fremont Street runs northwest along x - z = 2906 m. Descend between
    // Salesforce and 181 Fremont, then climb clear of the Market Street roofs.
    {entry, {4670, 700, 1764}, {-45, -18.15, 54}},
    {24, {4250, 368, 1344}, {-45, -10, 56}},
    {28, {3850, 177, 944}, {-45, -6, 59}},
    {32, {3526, 103, 620}, {-45, -1.5, 64}},
    {37, {3320, 92, 414}, {-48, 4, 68}},
    {42, {3140, 138, 234}, {-46, 4, 66}},
    {46, {2980, 200, 74}, {-43, -.5, 61}},
    // Pass east of the Transamerica Pyramid and Telegraph Hill.
    {49, {2860, 213, -72}, {-51, -4, 59}},
    {52, {2785, 196, -285}, {-61, -4, 60}},
    {56, {2685, 179, -665}, {-51, -7, 57}},
    {60, {2480, 179, -1080}, {-70, -9, 59}},
    {64, {2040, 171, -1460}, {-85, -6, 57}},
    {70, {1180, 152, -1650}, {-85, -5, 51}},
    {78, {-55, 133, -1640}, {-87, -6, 49}},
    {86, {-1275, 118, -1310}, {-88, -7, 51}},
    // The Presidio turn rolls out onto the suspension bridge.
    {94, {-2480, 170, -952}, {-65, -6, 54}},
    {99, {-3140, 194, -965}, {-44, -7, 55}},
    {103, {-3550, 165, -1120}, {-22, -5, 54}},
    {106, {-3780, 134, -1398}, {-11, -2, 52}},
    {109, gate(-1708, 112), {-6, 1, 54}},
    {112, gate(-2035, 97), {gateHeading, 4, 60}},
    {115, gate(-2336.62, 94), {gateHeading, 1.5, 67}},
    {120, gate(-2799, 94), {gateHeading, -2, 58}},
    {124, gate(-3161, 94), {gateHeading, 1, 58}},
    {129, gate(-3614.10, 94), {gateHeading, 2, 67}},
    {132, gate(-3890, 103), {-7, 5, 61}},
    // Climb around the Marin Headlands. Reveal the city behind the bridge
    // before returning above the main span, well clear of the cables.
    {135, gate(-4198, 141), {-16, 5, 57}},
    {140, {-4325, 285, -4750}, {-46, -5, 53}},
    {146, {-4990, 434, -5140}, {-100, -12, 52}},
    {152, {-5820, 475, -5070}, {-163, -16, 51}},
    {158, {-6220, 439, -4440}, {-222, -13, 49}},
    {164, {-5980, 346, -3660}, {-248, -9, 46}},
    {170, {-5330, 287, -3000}, {-262, -10, 49}},
    {179, {-4060, 220, -2710}, {-251, -10, 56}},
    // Arc past Alcatraz and settle into the downtown orbit.
    {188, {-2590, 174, -3020}, {-278, -5, 47}},
    {196, {-1450, 122, -3670}, {-274, -3, 39}},
    {203, {-425, 117, -4170}, {-250, -5, 41}},
    {208, {366, 151, -4295}, {-223, -10, 49}},
    {212, {994, 178, -4218}, {-180, -14, 55}},
    {216, {1500, 188, -3920}, {-161, -8, 52}},
    {222, {1930, 229, -3250}, {-194, -6, 46}},
    {230, {2730, 285, -2370}, {-182, -6, 44}},
    {239, {3574, 346, -1273}, {-151.5, -10, 43.7}},
    {bayFlightSeconds, lastEye, lastLens},
};
constexpr size_t count = std::size(route);
using Curve = std::array<Vec3, count>;

// A clamped cubic spline preserves both position and velocity at the joins
// with the descent and orbit. Solve once for the shared knot accelerations.
Curve accelerations(Vec3 Shot::* field, Vec3 initial, Vec3 final) {
    std::array<double, count> upper{};
    Curve a{};
    auto dt = [](size_t i) { return route[i + 1].second - route[i].second; };
    auto slope = [&](size_t i) { return (route[i + 1].*field - route[i].*field) * (1. / dt(i)); };
    for (size_t i = 0; i < count; i++) {
        const double before = i ? dt(i - 1) : 0., after = i + 1 < count ? dt(i) : 0.;
        auto rhs = (i + 1 < count ? slope(i) : final) - (i ? slope(i - 1) : initial);
        const double pivot = 2. * (before + after) - (i ? before * upper[i - 1] : 0.);
        upper[i] = after / pivot;
        a[i] = (rhs * 6. - (i ? a[i - 1] * before : Vec3{})) * (1. / pivot);
    }
    for (size_t i = count - 1; i > 0; --i)
        a[i - 1] = a[i - 1] - a[i] * upper[i - 1];
    return a;
}

Camera local(Vec3 eye, Vec3 lens) {
    auto g = fromBayChart(eye);
    return {position(g.lat, g.lon, g.alt), lens.x * rad, lens.y * rad, lens.z * rad};
}

// Hermite interpolation with a second derivative specified at arrival.
// Concentrate that correction in the last few seconds. This leaves the
// global part of the zoom logarithmic and avoids braking at the skyline.
double approach(double a, double b, double da, double db, double ddb, double t, int power) {
    const double value = std::lerp(a, b, t * t * (3. - 2. * t)) + t * (1. - t) * std::lerp(da, -db, t);
    const double curvature = 6. * (a - b) + 2. * da + 4. * db;
    return value + .5 * (ddb - curvature) * std::pow(t, power) * (1. - t) * (1. - t);
}

// Ease toward the eventual target from above the Pacific. Set the log
// range and tilt derivatives from the entry velocity on Fremont Street.
constexpr double diagonal = 1.4142135623730950488;
constexpr double endHeight = route[0].eye.y;
constexpr double endTilt = (90. + route[0].lens.y) * rad;
constexpr double downStreet = diagonal * entryVelocity.x;
const double along = endHeight * std::tan(endTilt);
const double range2 = endHeight * endHeight + along * along;
const double tiltSpeed = (endHeight * downStreet - along * entryVelocity.y) / range2;
const double logSpeed = (endHeight * entryVelocity.y + along * downStreet) / range2;

Camera dive(double t) {
    constexpr double tip = 10.;
    const double curvature = dot(entryVelocity, entryVelocity) / range2 - 2. * logSpeed * logSpeed;
    const double range = std::exp(approach(std::log(15500000.), .5 * std::log(range2), -.08 * entry,
                                           entry * logSpeed, entry * entry * curvature, t / entry, 10));
    const double tilt = approach(0., endTilt, 0., tiltSpeed * tip, -2. * logSpeed * tiltSpeed * tip * tip,
                                 std::max(0., 1. + (t - entry) / tip), 5);
    const double yaw = route[0].lens.x * rad * smooth(3., 14., t);
    const double offset = range * std::sin(tilt);
    auto focus = route[0].eye - Vec3{along / diagonal, endHeight, along / diagonal};
    auto p =
        fromBayChart(focus + Vec3{-std::sin(yaw) * offset, range * std::cos(tilt), std::cos(yaw) * offset});
    const double sweep = smooth(0., entry - tip, t);
    return {position(std::lerp(29., p.lat, sweep), std::lerp(-127., p.lon, sweep), p.alt), yaw,
            tilt - 90. * rad, std::lerp(43., route[0].lens.z, smooth(7., entry, t)) * rad};
}
} // namespace

Camera bayFlight(double seconds) {
    if (seconds < entry)
        return dive(std::max(0., seconds));
    if (seconds >= bayFlightSeconds) {
        const double angle = orbitRate * (seconds - bayFlightSeconds);
        return local(orbitCenter + Vec3{std::sin((45. + angle) * rad), 0., -std::cos((45. + angle) * rad)} *
                                       orbitRadius,
                     lastLens + Vec3{angle, 0., 0.});
    }
    constexpr double exitSpeed = orbitDiagonal * orbitRate * rad;
    static const Curve path = accelerations(&Shot::eye, entryVelocity, {exitSpeed, 0., exitSpeed});
    static const Curve aim = accelerations(&Shot::lens, {0., tiltSpeed / rad, 0.}, {orbitRate, 0., 0.});
    size_t i = 0;
    while (route[i + 1].second < seconds)
        ++i;
    const double dt = route[i + 1].second - route[i].second;
    const double b = (seconds - route[i].second) / dt, a = 1. - b;
    auto sample = [&](Vec3 Shot::* field, const Curve& accel) {
        return route[i].*field * a + route[i + 1].*field * b +
               (accel[i] * (a * a * a - a) + accel[i + 1] * (b * b * b - b)) * (dt * dt / 6.);
    };
    return local(sample(&Shot::eye, path), sample(&Shot::lens, aim));
}
} // namespace frog
