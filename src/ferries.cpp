#include "ferries.hpp"
#include "mesh_builder.hpp"
#include <algorithm>
#include <utility>

namespace frog {
namespace {
using namespace architecture;
enum Boat : uint32_t {
    Saloon,
    Sightseeing,
    Clipper,
    Bateau,
    WaterTaxi,
    DoubleEnder,
    WaterBus,
    Vedette,
    Count
};

struct Gate {
    double lat, lon, offset; // metres to starboard of the channel axis
};
struct Departure {
    Boat model;
    uint32_t paint;
    double phase; // seconds into this circuit at time zero
};

// Fit two lanes through the open bridge arches. The turn at each end
// widens to a semicircle, joined to the fairway with a common velocity.
// Each boat samples the same periodic Hermite curve on its own clock.
class Channel {
    struct Knot {
        Vec3 point;
        double pace, time{};
        Vec3 velocity{};
    };
    Geo anchor;
    double parallel;
    std::vector<Knot> knots;
    std::span<const Departure> boats;

  public:
    Channel(std::span<const Gate> gates, double speed, double level, std::span<const Departure> fleet)
        : anchor{gates[0].lat, gates[0].lon, level}, parallel(radius * rad * std::cos(anchor.lat * rad)),
          boats(fleet) {
        auto center = [&](size_t i) {
            return Vec3{parallel * (gates[i].lon - anchor.lon), 0,
                        radius * rad * (anchor.lat - gates[i].lat)};
        };
        size_t last = gates.size() - 1;
        knots.reserve(2 * gates.size() + 15);
        for (int sign : {1, -1}) {
            for (size_t j = 0; j <= last; ++j) {
                auto i = sign == 1 ? j : last - j;
                Vec3 p = center(i);
                Vec3 before = i ? unit(p - center(i - 1)) : Vec3{};
                Vec3 after = i < last ? unit(center(i + 1) - p) : Vec3{};
                Vec3 forward = unit(before + after) * sign, side{-forward.z, 0, forward.x};
                double pace = j == 0 || j == last ? speed * .58 : speed;
                for (int k = 0; k < (j == last ? 8 : 1); ++k) {
                    double t = k * pi / 8.;
                    auto offset = side * std::cos(t) + forward * std::sin(t);
                    knots.push_back({p + offset * gates[i].offset, pace});
                }
            }
        }
        knots.push_back(knots.front());
        for (size_t i = 0; i + 1 < knots.size(); ++i) {
            auto& k = knots[i];
            auto& next = knots[i + 1];
            Vec3 prev = knots[i ? i - 1 : knots.size() - 2].point;
            next.time = k.time + 2 * length(next.point - k.point) / (k.pace + next.pace);
            k.velocity = unit(unit(k.point - prev) + unit(next.point - k.point)) * k.pace;
        }
        knots.back().velocity = knots.front().velocity;
    }

    void sample(Geo eye, double seconds, std::vector<Vehicle>& out) const {
        if (std::abs(eye.lat - anchor.lat) > .20 || std::abs(eye.lon - anchor.lon) > .32)
            return;
        double east = radius * rad * std::cos(eye.lat * rad);
        double x = (anchor.lon - eye.lon) * east, z = (eye.lat - anchor.lat) * radius * rad;
        double period = knots.back().time;
        for (auto boat : boats) {
            double t = std::fmod(std::fmod(seconds, period) + boat.phase, period);
            if (t < 0)
                t += period;
            auto next = std::upper_bound(knots.begin(), knots.end() - 1, t,
                                         [](double s, const Knot& k) { return s < k.time; });
            const auto& a = next[-1];
            const auto& b = *next;
            double dt = b.time - a.time, u = (t - a.time) / dt, v = 1. - u;
            Vec3 d = b.point - a.point;
            Vec3 p = a.point + d * (u * u * (3. - 2. * u)) + (a.velocity * v - b.velocity * u) * (dt * u * v);
            Vec3 velocity =
                d * (6. * u * v / dt) + a.velocity * (v * (1. - 3. * u)) + b.velocity * (u * (3. * u - 2.));
            out.push_back({float(x + p.x * east / parallel), float(anchor.alt), float(z + p.z),
                           float(std::atan2(velocity.x, -velocity.z)), 0, boat.paint, boat.model});
        }
    }
};

// The Thames from Lambeth through Westminster, Blackfriars and the central
// opening at Tower Bridge. The Seine turns just west of the Ile de la Cite.
constexpr Gate thames[]{
    {51.491898, -0.123922, 40},  {51.494550, -0.123000, 10}, {51.498005, -0.122072, 14},
    {51.500851, -0.121771, 7.4}, {51.503200, -0.121450, 20}, {51.505040, -0.120950, 20},
    {51.506200, -0.120100, 18},  {51.507503, -0.118803, 22}, {51.508810, -0.116049, 17},
    {51.509517, -0.112404, 18},  {51.509720, -0.108050, 22}, {51.509943, -0.104219, 18},
    {51.509843, -0.100559, 20},  {51.509819, -0.098438, 15}, {51.509190, -0.096206, 19},
    {51.508744, -0.094145, 20},  {51.508149, -0.091752, 22}, {51.507604, -0.089343, 17},
    {51.507246, -0.087861, 12},  {51.507219, -0.085073, 18}, {51.506843, -0.081843, 23},
    {51.506300, -0.078600, 20},  {51.505516, -0.075365, 14}, {51.504810, -0.072220, 21},
    {51.504007, -0.069315, 22},  {51.502880, -0.065920, 32}, {51.502030, -0.062620, 41},
    {51.501850, -0.059050, 49},
};
constexpr Gate seine[]{
    {48.857597, 2.289070, 21}, {48.858767, 2.290635, 16}, {48.859810, 2.292070, 6.25},
    {48.861105, 2.293869, 11}, {48.862555, 2.296924, 10}, {48.863260, 2.299573, 11},
    {48.863460, 2.301780, 10}, {48.863507, 2.305520, 12}, {48.863565, 2.310407, 10},
    {48.863650, 2.313530, 10}, {48.863740, 2.315900, 13}, {48.863800, 2.318100, 11},
    {48.863370, 2.319590, 11}, {48.862504, 2.322217, 10}, {48.861800, 2.324690, 10},
    {48.860970, 2.327370, 10}, {48.860120, 2.329940, 9},  {48.859350, 2.332880, 10},
    {48.858816, 2.335461, 13}, {48.85844355, 2.3375662, 22}, {48.858228, 2.339500, 22},
};
constexpr Gate hudson[]{
    {40.702500, -74.024500, 155}, {40.708600, -74.022800, 103}, {40.715800, -74.022200, 92},
    {40.723700, -74.018300, 145}, {40.732500, -74.018000, 117}, {40.741000, -74.014600, 135},
};
constexpr Gate harbor[]{
    {40.697200, -74.018000, 130}, {40.693000, -74.024800, 146}, {40.686400, -74.030300, 155},
    {40.679100, -74.034900, 175}, {40.672800, -74.040250, 187},
};
constexpr Gate east[]{
    {40.696440, -74.009330, 98},
    {40.699750, -74.003420, 79},
    {40.702250, -73.999660, 64},
    {40.703800, -73.998300, 68},
};
constexpr Gate sumida[]{
    {35.645530, 139.764100, 48}, {35.650530, 139.764430, 47}, {35.655338, 139.766307, 28},
    {35.659272, 139.770659, 18}, {35.661970, 139.774439, 18}, {35.664470, 139.778380, 22},
    {35.667447, 139.780916, 18}, {35.670796, 139.782459, 19}, {35.671954, 139.784982, 20},
    {35.673023, 139.786423, 22}, {35.675100, 139.787180, 33},
};
constexpr Departure london[]{
    {Clipper, 0x344862, 108},      {Sightseeing, 0xb64629, 298},  {Saloon, 0x436e79, 449},
    {Clipper, 0x223746, 645},      {Sightseeing, 0xe26631, 883},  {Clipper, 0x353e51, 990},
    {Saloon, 0x9e4a35, 1120},      {Sightseeing, 0x2a4775, 1309}, {Clipper, 0x435269, 1462},
    {Sightseeing, 0xde5223, 1645}, {Saloon, 0x30455b, 1798},      {Clipper, 0x354962, 2017},
    {Sightseeing, 0xb74826, 2182}, {Saloon, 0xa76a43, 2348},      {Clipper, 0x2b455f, 2494}};
constexpr Departure paris[]{{Bateau, 0x3d8d9f, 35},    {Vedette, 0xb63c36, 261}, {Bateau, 0x206384, 480},
                            {Vedette, 0xda6b40, 719},  {Bateau, 0x3288ac, 976},  {Bateau, 0x347974, 1203},
                            {Vedette, 0xa43637, 1445}, {Bateau, 0x347e9d, 1731}, {Bateau, 0x448e9e, 2007},
                            {Vedette, 0xc4412d, 2185}, {Bateau, 0x2d718e, 2437}};
constexpr Departure westSide[]{{WaterTaxi, 0x27618b, 57},  {WaterTaxi, 0x204d78, 208},
                               {WaterTaxi, 0x1f4376, 433}, {WaterTaxi, 0x246393, 594},
                               {WaterTaxi, 0x255c89, 852}, {WaterTaxi, 0x294c7e, 976}};
constexpr Departure narrows[]{{DoubleEnder, 0xf78219, 29}, {DoubleEnder, 0xea7418, 704}};
constexpr Departure eastSide[]{
    {WaterTaxi, 0x234b7b, 31}, {WaterTaxi, 0x30659a, 210}, {WaterTaxi, 0x214c79, 366}};
constexpr Departure tokyo[]{{WaterBus, 0x3f697a, 135},  {WaterBus, 0x4d5774, 397},
                            {WaterBus, 0x264056, 796},  {WaterBus, 0x385169, 1048},
                            {WaterBus, 0x8a4036, 1441}, {WaterBus, 0x256286, 1765}};

constexpr Paint livery{0x1ffffff, steel}, enamel{0xf0efe9, steel}, tread{0x9c9f97}, rubber{0x21282d},
    timber{0xa76a45}, blueGlass{0x293f4a, glass}, darkGlass{0x1f2d37, glass}, orange{0xec6528},
    wakeTint{0xc6dee2, Finish(7)};
constexpr Vec3 eastward{1, 0, 0}, aft{0, 0, 1};

struct Yard : Builder {
    void startBoat(std::string_view label) {
        name = label;
        start();
    }

    // The varying widths of the topsides and waterline make the hull
    // plates non-planar. Give each half its own geometric normal.
    void hull(double x, double length, double width, double deck, Paint side, bool doubleEnded = false) {
        constexpr double stations[]{-.5, -.455, -.368, -.225, .225, .368, .455, .5};
        constexpr double ordinary[]{.065, .55, .88, 1., 1., .985, .935, .86};
        constexpr double symmetric[]{.73, .89, .98, 1., 1., .98, .89, .73};
        double height[]{-.5, .12, deck - .27, deck - .10, deck};
        Paint finish[]{rubber, side, rubber, side};
        auto point = [&](int station, int sign, int level) {
            double beam = doubleEnded ? symmetric[station] : ordinary[station];
            double flare = level == 0 ? .8 : level == 1 ? .94 : 1.;
            return Vec3{x + sign * width * .5 * beam * flare, height[level],
                        length * stations[station] * (.7 + .3 * flare)};
        };
        for (int k = 0; k < 4; ++k) {
            auto plate = [&](int i, int a, int j, int b) {
                auto p = point(i, a, k), q = point(j, b, k), r = point(j, b, k + 1), s = point(i, a, k + 1);
                triangle(p, q, r, finish[k]);
                triangle(p, r, s, finish[k]);
            };
            for (int i = 0; i < 7; ++i) {
                plate(i, -1, i + 1, -1);
                plate(i + 1, 1, i, 1);
            }
            plate(0, 1, 0, -1);
            plate(7, -1, 7, 1);
        }
        for (int i = 0; i < 7; ++i)
            quad(point(i, 1, 4), point(i, -1, 4), point(i + 1, -1, 4), point(i + 1, 1, 4), tread);
    }

    // The material 7 fragment shader reads signed distance across the
    // wake and unit distance aft. Densify at the turbulent leading edge.
    void wake(double stern, double beam, double tail, double spread) {
        auto& mesh = meshes.back();
        for (int i = 0; i <= 12; ++i) {
            double v = i * i / 144., w = std::lerp(beam, spread, v);
            auto k = uint32_t(mesh.vertices.size());
            for (int u = -1; u <= 1; ++u)
                vertex({u * w, .20, stern + v * tail}, up, u, v, wakeTint);
            if (i)
                for (auto j = k; j < k + 2; ++j)
                    mesh.indices.insert(mesh.indices.end(), {j - 3, j, j + 1, j - 3, j + 1, j - 2});
        }
    }

    void rail(Vec3 a, Vec3 b, double height, int posts) {
        auto run = b - a;
        auto mid = (a + b) * .5;
        for (double y : {.39, .69, 1.})
            panel(mid + up * (y * height), run * .5, up * (y == 1. ? .032 : .018),
                  y == 1. ? whiteSteel : zinc);
        for (int i = 0; i <= posts; ++i)
            panel(a + run * (double(i) / posts) + up * (height * .5), unit(run) * .034, up * (height * .5),
                  whiteSteel);
    }

    // A continuous window ribbon, raked windscreen and separate roof lip.
    void saloon(Vec3 base, double width, double depth, double rise, double rake, int panes, Paint paint) {
        double sill = rise * .28, cap = .16, opening = rise - sill - cap;
        auto low = base + up * sill, high = base + up * (rise - cap) + aft * (rake * .5);
        taper(base, low, width, depth, width, depth, paint);
        taper(low, high, width, depth, width - .18, depth - rake, blueGlass);
        box(high + up * (cap * .5), width + .22, cap, depth - rake + .25, enamel);
        for (double s : {-1., 1.}) {
            Vec3 edge = low + eastward * (s * (width * .5 + .018));
            auto v = up * opening - eastward * (s * .09);
            for (int i = 0; i <= panes; ++i) {
                double f = double(i) / panes;
                auto a = edge + aft * ((f - .5) * (depth - .16));
                auto d = v + aft * ((1. - f) * rake);
                panel(a + d * .5, aft * (-s * (i == 0 || i == panes ? .083 : .046)), d * .5, whiteSteel);
            }
            auto face = low + aft * (s * (depth * .5 + .018));
            auto d = up * opening + aft * (s < 0 ? rake : 0);
            for (int i = -2; i <= 2; ++i)
                panel(face + eastward * ((width - .32) * i * .25) + d * .5, eastward * (s * .057), d * .5,
                      whiteSteel);
        }
    }

    void raft(Vec3 center, double width) {
        auto ends = eastward * (width * .5);
        tube(center - ends, center + ends, .30, whiteSteel, 12, true);
        for (double s : {-.31, .31}) {
            auto u = center + eastward * (width * s);
            tube(u - eastward * .036, u + eastward * .036, .314, rubber, 12);
        }
    }

    void lifeRing(Vec3 center, double sign, bool flat = false) {
        auto spoke = [&](int n) {
            double a = sign * n * pi / 6;
            if (flat)
                return eastward * (1.36 * std::cos(a)) - aft * (1.36 * std::sin(a));
            return up * std::cos(a) + aft * std::sin(a);
        };
        for (int i = 0; i < 12; ++i) {
            auto p = spoke(i), q = spoke(i + 1);
            quad(center + p * .21, center + p * .34, center + q * .34, center + q * .21,
                 i % 3 ? orange : enamel);
        }
    }

    // Paired benches with a clear central aisle. Vary the occupied seats
    // and coats per row to break up long bands in overhead views.
    void passengers(Vec3 front, int rows) {
        constexpr Paint coats[]{{0x274568}, {0x384243}, {0xbb4839}, {0xe5d6b7}, {0x506d91},
                                {0x836e49}, {0x394459}, {0x5a7792}, {0xdddcd7}};
        constexpr Paint hair[]{{0x544535}, {0x342723}, {0xb79567}, {0x221e1a}, {0x908c85}};
        for (int row = 0; row < rows; ++row) {
            for (int s : {-1, 1}) {
                auto p = front + Vec3{1.63 * s, .54, row * 1.05};
                panel(p - up * .29, eastward * .81, up * .25, zinc);
                box(p, 2.10, .24, .54, timber);
                box(p + Vec3{0, .26, .22}, 2.1, .40, .12, livery);
                for (int i : {0, 1, 2}) {
                    int id = 7 * row + 3 * (s + 1) + i;
                    if (id % 4 == 2 || id % 7 == 3)
                        continue;
                    auto a = p + Vec3{.68 * (i - 1), .09, -.055};
                    auto b = a + Vec3{.022 * (id % 5 - 2), .46 + .036 * (id % 4), -.064};
                    taper(a, b, .34, .32, .41, .25, coats[id % std::size(coats)]);
                    taper(b, b + up * .236, .206, .206, .179, .20, hair[id % std::size(hair)]);
                    panel(b + Vec3{.018 * (id % 3 - 1), .091, -.11}, eastward * (-.071), up * .079,
                          id % 3 ? Paint{0xc59274} : Paint{0x835340});
                }
            }
        }
    }

    void cabinRoof() {
        // Recessed walkway, hatches and paired buoyancy packs on the
        // otherwise almost white top of the Thames saloon boat.
        panel({0, 5.17, -1.04}, aft * 8.45, eastward * .43, tread);
        for (double s : {-1., 1.}) {
            beam({s * .52, 5.225, -8.26}, {s * .52, 5.225, 6.72}, .055, .054, zinc);
            for (double z : {-7.55, -3.26, 1.04, 5.65})
                box({s * .52, 5.21, z}, .076, .13, .075, iron);
            for (double z : {4.76, 6.22})
                lifeRing({s * 2.09, 5.18, z}, 1., true);
            box({s * 1.28, 5.30, -.78}, 1.21, .30, 1.86, Paint{0xeb993c});
            for (double z : {-1.36, -.2})
                box({s * 1.28, 5.46, z}, 1.23, .04, .075, rubber);
            box({s * 2.46, 5.22, -6.94}, .67, .14, .99, tread);
            box({s * 2.46, 5.31, -6.94}, .59, .065, .86, whiteSteel);
        }
        box({0, 5.35, 6.92}, .44, .38, .43, zinc);
        box({0, 5.58, 6.92}, .59, .079, .44, rubber);
    }

    void cruiser(Boat boat) {
        startBoat(boat == Vedette       ? "Paris excursion launch"
                  : boat == Sightseeing ? "Open sightseeing launch"
                                        : "Thames saloon cruiser");
        hull(0, 34., 8.2, 1.05, enamel);
        saloon({0, 1.05, .84}, 7.22, 26.6, 2.28, .82, 12, enamel);
        for (double s : {-1., 1.}) {
            box({3.625 * s, 1.38, 1.1}, .066, .16, 25.6, livery);
            box({3.69 * s, 3.07, 1.0}, .085, .15, 25.4, rubber);
            for (double z : {-10., -1., 10.}) {
                box({3.68 * s, 1.94, z}, .17, 1.78, .40, enamel);
                lifeRing({3.80 * s, 2.21, z}, s);
            }
            rail({3.39 * s, 1.05, 15.54 + s * .98}, {3.39 * s, 1.05, 15.54 - s * .98}, .91, 2);
            rail({3.51 * s, 3.33, 1.6 + s * 12.4}, {3.51 * s, 3.33, 1.6 - s * 12.4}, .93, 11);
            beam({3.66 * s, 3.31, 13.87}, {3.29 * s, 1.05, 14.62}, .125, .125, enamel);
            raft({1.62 * s, 3.98, 12.89}, 2.49);
            box({1.62 * s, 3.52, 12.89}, 2.47, .38, .55, tread);
            box({1.62 * s, 3.78, 13.27}, 2.61, .78, .13, timber);
            box({1.62 * s, 4.17, 13.27}, 2.62, .068, .15, whiteSteel);
            box({3.37 * s, .55, 16.899}, .87, .18, .15, rubber);
        }
        rail({-3.36, 1.05, 16.48}, {3.36, 1.05, 16.48}, .91, 5);
        rail({-3.51, 3.33, 14.0}, {3.51, 3.33, 14.0}, .93, 6);
        rail({3.51, 3.33, -10.8}, {-3.51, 3.33, -10.8}, .93, 6);
        box({0, 1.58, 16.54}, 2.32, .64, .08, livery);
        box({0, 1.58, 16.59}, 2.08, .47, .04, enamel);
        for (double x : {-1.57, 1.57}) {
            box({x, 2.14, 14.185}, .94, 2.10, .105, timber);
            box({x, 2.51, 14.25}, .71, .99, .045, darkGlass);
        }
        if (boat == Vedette) {
            saloon({0, 3.33, -7.56}, 4.34, 4.51, 1.78, .25, 3, enamel);
            passengers({0, 3.33, -4.14}, 13);
            for (double s : {-1., 1.}) {
                box({3.47 * s, 3.51, .36}, .12, .36, 22.5, livery);
                beam({s * 2.32, 3.33, 8.96}, {s * 2.32, 5.12, 8.10}, .083, .083, whiteSteel);
                beam({s * 2.32, 3.33, 3.1}, {s * 2.32, 5.12, 3.1}, .083, .083, whiteSteel);
            }
            box({0, 5.15, 5.68}, 5.39, .13, 5.76, livery);
        } else if (boat == Sightseeing) {
            passengers({0, 3.33, -8.3}, 11);
            saloon({0, 3.33, 7.23}, 5.34, 6.37, 1.98, -.33, 4, enamel);
            for (double x : {-1.14, 1.14})
                box({x, 5.38, 7.45}, 1.56, .14, 2.2, orange);
            box({0, 3.56, -10.68}, 6.83, .43, .16, livery);
        } else {
            saloon({0, 3.33, -1.32}, 6.12, 18.9, 1.82, .84, 10, enamel);
            for (double s : {-1., 1.}) {
                box({3.08 * s, 3.56, -1.4}, .061, .18, 18.6, livery);
                lifeRing({3.59 * s, 4.04, 7.6}, s);
                box({s * 2.78, 4.64, 8.21}, .26, 1.08, .27, enamel);
                box({s * 2.74, 3.73, 9.67}, .64, .82, 2.21, timber);
            }
            cabinRoof();
            saloon({0, 4.20, -10.04}, 3.37, 2.32, 1.44, -.19, 2, enamel);
            raft({0, 3.65, 9.17}, 1.96);
        }
        // The slower excursion launches turn in the narrower Seine.
        wake(15.96, 3.26, boat == Vedette ? 19.4 : 29., 7.1);
    }

    void catamaran(bool express) {
        startBoat(express ? "Thames commuter catamaran" : "Harbour water taxi");
        double length = express ? 36. : 26., width = express ? 9.2 : 8.;
        double offset = width * .5 - 1.18;
        for (double s : {-1., 1.})
            hull(offset * s, length, 2.36, 1.52, express ? rubber : livery);
        box({0, 1.25, .32}, width - .26, .59, length - 4.42, express ? enamel : livery);
        double depth = express ? 27. : 17.3;
        saloon({0, 1.545, .59}, width - .84, depth, 2.42, express ? 2.56 : 1.35, 8,
               express ? enamel : livery);
        for (double s : {-1., 1.}) {
            double x = s * (width * .5 - .27);
            double dz = depth * .5;
            rail({x, 1.545, .26 + dz * s}, {x, 1.545, .26 - dz * s}, .91, 9);
            box({x, 1.91, .43}, .25, .53, depth + .18, enamel);
            beam({x, 2., -dz + .47}, {x, 3.91, -dz + 3.8}, .19, .42, enamel);
            beam({x, 2., dz + .19}, {x, 3.94, dz - .72}, .27, .92, enamel);
            lifeRing({x + s * .19, 2.39, dz - .07}, s);
        }
        if (express) {
            saloon({0, 3.96, -7.6}, 4.32, 4.9, 1.33, .84, 4, enamel);
            for (double s : {-1., 1.}) {
                box({2.6 * s, 4.11, 4.49}, 1.3, .28, 4.47, zinc);
                box({4.19 * s, 2.22, 1.11}, .11, .19, 23.1, livery);
            }
            box({0, 3.99, 1.78}, 3.64, .06, 10.9, livery);
            wake(16.97, 3.58, 28., 7.1);
        } else {
            saloon({0, 3.965, -4.48}, 4.84, 4.87, 2.19, -.36, 4, enamel);
            passengers({0, 3.965, -.98}, 8);
            for (double s : {-1., 1.}) {
                rail({3.37 * s, 3.965, .94 + s * 7.45}, {3.37 * s, 3.965, .94 - s * 7.45}, 1., 7);
                taper({3.13 * s, 3.96, 7.24}, {3.13 * s, 6.29, 7.77}, .64, 3.36, .35, 1.28, enamel);
                box({3.13 * s, 6.32, 7.77}, .38, .11, 1.3, rubber);
                beam({3.5 * s, 4.0, -5.7}, {3.5 * s, 2.1, -9.55}, .22, .53, enamel);
                box({s * 1.5, 6.25, -4.31}, .64, .19, 1.67, rubber);
            }
            rail({-3.37, 3.965, 8.39}, {3.37, 3.965, 8.39}, 1., 7);
            box({0, 6.72, -3.87}, .16, 1.16, .19, zinc);
            box({0, 7.21, -3.87}, 1.45, .19, .32, enamel);
            wake(12.28, 3.45, 70., 19.8);
        }
    }
    // The Seine shuttle has three small hulls and transverse glazing ribs.
    // The Sumida bus has a deeper centre hull and a dark, swept-back canopy.
    void panoramic(bool japan) {
        startBoat(japan ? "Sumida water bus" : "Seine panoramic shuttle");
        if (japan) {
            hull(0, 36., 8.24, 1.21, zinc);
        } else {
            for (double x : {-3.04, 0., 3.04})
                hull(x, 31., 2.04, 1.2, rubber);
        }
        double front = japan ? -14.94 : -11.55, rear = japan ? 12.51 : 9.82;
        box({0, 1.04, .33}, 8.14, .36, japan ? 30.9 : 26.83, enamel);
        constexpr double profile[][2]{{-3.66, 0.},   {-3.64, .78}, {-3.27, 1.92}, {-2.47, 2.52},
                                      {-1.43, 2.76}, {0., 2.85},   {1.43, 2.76},  {2.47, 2.52},
                                      {3.27, 1.92},  {3.64, .78},  {3.66, 0.}};
        auto rib = [&](int k, double t, double expand = 0.) {
            auto [x, y] = profile[k];
            double dz = (japan ? 1.44 : .65) * y;
            return Vec3{x * (1. + expand), 1.22 + y * (1. + expand),
                        std::lerp(front + dz, rear - .21 * y, t)};
        };
        Paint frame = japan ? zinc : enamel;
        int ribs = japan ? 8 : 12;
        for (int i = 0; i < 10; ++i) {
            auto a = rib(i, 0), b = rib(i, 1), c = rib(i + 1, 1), d = rib(i + 1, 0);
            Paint pane = i == 0 || i == 9 ? livery : japan ? darkGlass : blueGlass;
            quad(a, b, c, d, pane);
            for (int j = 0; j <= ribs; ++j) {
                double f = double(j) / ribs;
                quad(rib(i, f - .003, .009), rib(i, f + .003, .009), rib(i + 1, f + .003, .009),
                     rib(i + 1, f - .003, .009), frame);
            }
            triangle({0, 1.22, front}, a, d, pane);
            triangle({0, 1.22, rear}, c, b, pane);
        }
        for (double s : {-1., 1.}) {
            double x = s * 3.82;
            rail({x, 1.22, 13.55 * s}, {x, 1.22, -13.55 * s}, .93, 12);
            box({x, 1.47, .64}, .13, .48, japan ? 27.7 : 24.3, livery);
            lifeRing({x + s * .16, 1.99, 9.18}, s);
            box({s * 1.69, 1.57, rear + 1.07}, 1.8, .63, .79, frame);
            beam({s * 2.47, 3.78, front + (japan ? 3.6 : 1.61)}, {s * 2.47, 3.78, rear - .51}, .12, .15,
                 frame);
        }
        for (int j = -2; j <= 2; ++j) {
            double x = 1.26 * j, h = 2.78 - .07 * j * j;
            beam({x, 1.24, rear + .03}, {x, 1.24 + h, rear + .03 - .21 * h}, .088, .09, frame);
        }
        box({0, 2.24, rear - .12}, 1.34, 2.04, .54, frame);
        box({0, 2.57, rear + .165}, .98, 1.11, .04, darkGlass);
        rail({-3.48, 1.22, 13.56}, {3.48, 1.22, 13.56}, .93, 7);
        saloon({0, 1.22, japan ? -12.42 : -11.36}, 3.4, 3.37, 2.46, japan ? 1.18 : -.12, 3, enamel);
        if (japan) {
            box({0, 4.07, .57}, 1.58, .22, 15.48, zinc);
            box({0, 4.34, 4.12}, .15, .49, .28, rubber);
            box({0, 4.60, 4.12}, 1.54, .18, .31, enamel);
            wake(16.89, 3.13, 34., 11.4);
        } else {
            box({0, 4.11, -1.35}, 1.14, .12, 2.07, tread);
            wake(14.51, 3.29, 21., 7.64);
        }
    }

    void harbourFerry() {
        startBoat("Double-ended harbour ferry");
        hull(0, 94.5, 21.2, 2.91, rubber, true);
        for (int level = 0; level < 4; ++level) {
            double y = 2.91 + level * 3.25, width = level == 3 ? 17.6 : 20.26,
                   depth = level == 3 ? 65.4 : 86.5;
            double cabin = depth - (level == 3 ? 12.4 : 18.);
            box({0, y + .47, 0}, width, .94, cabin, livery);
            box({0, y + 1.79, 0}, width - .15, 1.70, cabin, darkGlass);
            box({0, y + 2.95, 0}, width + .13, .60, depth, livery);
            for (double side : {-1., 1.}) {
                double x = width * .5 * side;
                for (int i = -12; i <= 12; ++i)
                    panel({x, y + 1.79, cabin * i / 25.}, aft * (-side * .34), up * .85, livery);
                for (double end : {-1., 1.}) {
                    double z = end * (depth + cabin) * .25;
                    box({x, y + 1.55, z}, .33, 3.1, .38, livery);
                    box({x, y + .45, z}, .26, .9, (depth - cabin) * .5, livery);
                }
                box({0, y + .22, side * depth * .5}, width, .44, .22, rubber);
                rail({-x, y + .42, side * depth * .5}, {x, y + .42, side * depth * .5}, .94, 12);
            }
        }
        box({0, 15.94, 0}, 16.87, .09, 64.95, tread);
        for (double end : {-1., 1.}) {
            saloon({0, 15.98, end * 26.6}, 10.85, 7.62, 3.36, -end * .44, 7, enamel);
            box({0, 20.38, end * 24.64}, .27, 2.11, .27, zinc);
            box({0, 21.33, end * 24.64}, 3.66, .28, .48, enamel);
            for (double side : {-1., 1.}) {
                auto base = Vec3{side * 4.79, 15.96, end * 8.99};
                taper(base, base + up * 3.62, 4.18, 6.94, 3.84, 5.82, livery);
                box(base + up * 4.16, 3.84, 1.09, 5.82, rubber);
                for (int i = 0; i < 5; ++i)
                    raft({side * 7.25, 16.34, end * (14.2 + i * 1.4)}, 1.83);
            }
        }
        wake(45.25, 8.68, 111., 34.6);
    }
};
} // namespace

std::vector<Landmark> riverFleet() {
    Yard yard;
    yard.meshes.reserve(Count);
    yard.cruiser(Saloon);
    yard.cruiser(Sightseeing);
    yard.catamaran(true);
    yard.panoramic(false);
    yard.catamaran(false);
    yard.harbourFerry();
    yard.panoramic(true);
    yard.cruiser(Vedette);
    return std::move(yard.meshes);
}

void sailRivers(Geo eye, double seconds, std::vector<Vehicle>& out) {
    if (!std::isfinite(seconds) || !std::isfinite(eye.lat) || !std::isfinite(eye.lon) ||
        !std::isfinite(eye.alt))
        return;
    static const Channel channels[]{{thames, 4.8, 0., london},    {seine, 3.25, seineLevel, paris},
                                    {hudson, 10.3, 0., westSide}, {harbor, 7.8, 0., narrows},
                                    {east, 7.5, 0., eastSide},    {sumida, 4.35, 0., tokyo}};
    for (auto& channel : channels)
        channel.sample(eye, seconds, out);
}
} // namespace frog
