#include "airside_mesh.hpp"

namespace frog::airside {
namespace {
constexpr double metre = radius * rad;
}
const Airport* nearby(Geo at) {
    for (auto* site : {&sfo, &haneda})
        if (std::abs(at.lat - site->reference.lat) < .13 && std::abs(at.lon - site->reference.lon) < .16)
            return site;
    return nullptr;
}

Geo Airport::location(Vec3 p) const {
    double c = std::cos(angle * rad), s = std::sin(angle * rad);
    return {reference.lat - (s * p.x + c * p.z) / metre,
            reference.lon + (c * p.x - s * p.z) / (metre * std::cos(reference.lat * rad)), p.y};
}
Vec3 Airport::local(Geo at) const {
    double c = std::cos(angle * rad), s = std::sin(angle * rad);
    double x = (at.lon - reference.lon) * metre * std::cos(reference.lat * rad);
    double z = (reference.lat - at.lat) * metre;
    return {c * x + s * z, at.alt, c * z - s * x};
}

// Large gates and their parked aircraft reach well past the walls.
// Restrict proxy replacement to the buildings in the terminal survey.
// This leaves neighbouring hotels, cargo hangars and workshops intact.
bool Airport::replaces(Geo point) const {
    auto p = local(point);
    auto inside = [&](double x1, double x2, double z1, double z2) {
        return p.x >= x1 && p.x <= x2 && p.z >= z1 && p.z <= z2;
    };
    if (reference.lat == sfo.reference.lat)
        return inside(-296, 218, -294, 255) || inside(130, 371, -82, 551) || inside(112, 354, -415, -142) ||
               inside(-74, 2, -432, -215) || inside(-605, -141, -453, -217) || inside(-725, -252, -30, 119) ||
               inside(-180, -48, 147, 622) || inside(-579, -257, 104, 515) || inside(-390, -196, 21, 206);
    return inside(20, 223, -331, 552) || inside(109, 171, -921, -298) || inside(570, 909, -343, 535) ||
           inside(623, 698, -835, -287) || inside(-1355, -1138, -601, 292) ||
           inside(-1497, -1372, -182, -5) || inside(-1361, -805, -622, -527) ||
           inside(-933, -830, -536, -492) || inside(238, 321, -538, 365) || inside(462, 563, -191, 427) ||
           inside(476, 547, -551, -390);
}

Float4 chart(Geo eye) {
    auto* site = nearby(eye);
    if (!site)
        return {};
    auto g = site->reference;
    double parallel = radius * std::cos(g.lat * rad);
    return {float((eye.lon - g.lon) * rad * parallel), float((g.lat - eye.lat) * metre), float(parallel),
            float(g.alt)};
}

// Terrain tiles contain roof returns. The aircraft, terminal, bridge
// shoes and wheel contact points must all use one level across pages.
// Keep the graded apron inside the nearest runway's earthwork.
double grade(Geo at, double distance, double original) {
    auto* site = nearby(at);
    if (!site || distance >= 11000.)
        return original;
    auto p = site->local(at);
    auto edge = [&](double x, double z, double halfX, double halfZ) {
        return std::max(std::abs(p.x - x) - halfX, std::abs(p.z - z) - halfZ);
    };
    double d = site == &sfo ? edge(-172, 65, 665, 646)
                            : std::min(edge(474, -130, 610, 828), edge(-1115, -221, 410, 580));
    return std::lerp(original, site->reference.alt,
                     (1. - smooth(0., 59., d)) * (1. - smooth(8500., 11000., distance)));
}

std::span<const Sight> landmarks() {
    static const auto all = [] {
        std::vector<Sight> entries;
        auto add = [&](const Airport& a, std::span<const Group> groups, std::string_view city) {
            for (auto& g : groups)
                entries.push_back({g.name,
                                   city,
                                   a.location(g.pin),
                                   g.dx,
                                   g.dz,
                                   a.angle,
                                   0.,
                                   g.build,
                                   false,
                                   {},
                                   a.reference.alt});
        };
        add(sfo, sanFrancisco(), "San Francisco");
        add(haneda, tokyo(), "Tokyo");
        return entries;
    }();
    return all;
}

// Sheet-metal podiums and glazed concourse bands follow the departures
// deck, including the shallow transfer corridors between terminal halls.
void terminal(Builder& b, Vec3 p, double w, double d, double h, unsigned design) {
    Basis hold(b);
    hold.at(b, p);
    bool cool = design == 2u, low = design == 0u;
    Paint skirt = cool ? Paint{0x8b969b, serviceWall} : Paint{0x978f82, serviceWall};
    double belt = low ? 4.7 : 5.4;
    b.box({0, (belt - 1.) * .5, 0}, w, belt + 1., d, skirt);
    b.box({0, belt, 0}, w + .6, .64, d + .6, rail);
    b.box({0, (belt + h) * .5, 0}, w - .44, h - belt, d - .44,
          cool ? tinted : Paint{0x49565b, terminalGlass});
    if (h > 18.) {
        double ledge = std::min(h - 3., belt + 6.65);
        b.box({0, ledge, 0}, w + .56, .91, d + .56, ivory);
        b.box({0, ledge - .66, 0}, w + .69, .32, d + .69, rail);
    }
    b.box({0, h - 1.23, 0}, w + .04, 1.62, d + .04, cladding);
    b.box({0, h - .51, 0}, w + 1.17, .4, d + 1.17, rail);
    b.box({0, h - .17, 0}, w + 1.65, .36, d + 1.65, low ? tar : silver);
    if (!low) {
        bool longX = w > d;
        double span = std::max(d, w), breadth = std::min(d, w);
        int n = std::max(1, int(std::floor(span / 37.)));
        for (int i = 0; i < n; i++) {
            double u = span * ((i + .5) / n - .5);
            if ((i + design) % 5 == 2)
                continue;
            double v = .14 * breadth * ((i & 1) ? -1. : 1.);
            auto at = [&](double t, double y) { return Vec3{longX ? u + t : v, y, longX ? v : u + t}; };
            b.box(at(0, h + .28), longX ? 11. : 4., .58, longX ? 4. : 11., rail);
            b.box(at(0, h + .91), longX ? 9.8 : 3.4, 1., longX ? 3.4 : 9.8, aluminum);
            for (int j : {-3, 0, 3})
                b.tube(at(j, h + 1.36), at(j, h + 1.53), 1.13, ink, 8, true);
        }
        for (int j : {-1, 1}) {
            double sign = double(j);
            int n = std::max(1, int(span / 13.));
            for (int i = 0; i < n; i++) {
                double u = span * ((i + .5) / n - .5), v = sign * (breadth * .5 + .08);
                b.box({longX ? u : v, h * .5, longX ? v : u}, .61, h - .87, .61, cool ? ivory : aluminum);
            }
        }
    }
    hold.restore(b);
}

void walkway(Builder& b, Vec3 a, Vec3 c, double width) {
    auto support = unit(cross(up, c - a));
    b.beam(a, c, width, 3.29, tinted);
    for (int sign : {-1, 1}) {
        Vec3 rise = up * (1.86 * sign);
        b.beam(a + rise, c + rise, width + .61, .52, sign == 1 ? aluminum : rail);
    }
    int n = std::max(1, int(length(a - c) / 20.));
    for (int i = 0; i < n; i++) {
        auto p = a + (c - a) * ((i + .5) / n);
        b.box({p.x, (p.y - 3.) * .5, p.z}, 1.6, p.y - 1., 1.6, cast);
        b.beam(p - up * 2.37 - support * (width * .5), p - up * 2.37 + support * (width * .5), 1.21, .83,
               cast);
    }
}

void garage(Builder& b, Vec3 p, double w, double d, int floors) {
    double h = floors * 3.27;
    Basis hold(b);
    hold.at(b, p);
    b.box({0, h * .5 - 1., 0}, w - .9, h + 1., d - .9, garageOpen);
    for (int i = 0; i <= floors; ++i)
        b.box({0, i * 3.27, 0}, w, 1.41, d, i == floors ? tar : aluminum);
    b.panel({0, h + .743, 0}, south * (d * .496), east * (w * .497),
            {(uint32_t(w) << 24) | 0x696a67u, parkingDeck});
    for (int j : {-1, 1}) {
        for (int i = 1, n = std::max(1, int(d / 10.)); i < n; ++i)
            b.box({j * w * .5, h * .5, (double(i) / n - .5) * d}, .51, h, .67, cast);
        b.box({j * w * .34, h + 1.9, j * d * .38}, 7., 4.8, 11., ivory);
    }
    constexpr Paint cars[] = {ink, rail, whiteSteel, aluminum, iron, ivory};
    for (int row = -2; row <= 2; ++row) {
        double x = row * w * .17;
        double span = std::min(112., d * .83);
        int count = int(span / 2.91);
        for (int i = 0; i < count; i++) {
            unsigned seed = unsigned(i * 73 + row * 361);
            if (seed % 11u < 3)
                continue;
            double z = (i - count / 2) * 2.91;
            b.taper({x, h + .744, z}, {x, h + 1.951, z}, 4.42, 1.84, 3.61, 1.61, cars[seed % 6u]);
        }
    }
    hold.restore(b);
}

void halo(Builder& b, Vec3 p, double r, double top, double h, int sides, Paint paint) {
    auto q = p + up * h;
    for (int j = 0; j < sides; ++j) {
        auto u = ring(j * 2 * pi / sides), v = ring((j + 1) * 2 * pi / sides);
        b.quad(p + u * r, p + v * r, q + v * top, q + u * top, paint);
        b.triangle(q, q + u * top, q + v * top, paint);
        b.triangle(p, p + v * r, p + u * r, paint);
    }
}
} // namespace frog::airside
