#include "street_life.hpp"
#include "street_furniture.hpp"
#include "shibuya.hpp"
#include "city_stream.hpp"
#include "mesh_builder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <utility>

namespace frog {
namespace {
using namespace architecture;
using namespace street;

constexpr Finish illuminated = static_cast<Finish>(23), clearcoat = static_cast<Finish>(24),
                 windshield = static_cast<Finish>(25), shadow = static_cast<Finish>(26);
constexpr Paint body{0x1ffffff, clearcoat}, rubber{0x151619}, trim{0x212428}, pane{0x213845, windshield},
    amber{0xffb43a, lamp}, ivory{0xeae4d2}, headlamp{0xffefd0, lamp}, tail{0xd91e14, beacon},
    castIron{0x282f31, steel}, pole{0x797f7f, steel};
constexpr Vec3 east{1, 0, 0}, aft{0, 0, 1};

// Planar details laid on the sides and ends of the body. Widths refer to
// the full panel, and winding is kept outwards on both sides.
void flank(Builder& b, double x, double y, double z, double w, double h, Paint paint) {
    b.panel({x, y, z}, aft * (x > 0 ? -.5 * w : .5 * w), up * (.5 * h), paint);
}
void face(Builder& b, double x, double y, double z, double w, double h, Paint paint) {
    b.panel({x, y, z}, east * (z > 0 ? .5 * w : -.5 * w), up * (.5 * h), paint);
}

// Body dimensions and windscreen/hatch setbacks in metres. The same
// axle spacing is used for wheel contact when the road has a gradient.
struct Shape {
    double length, width, height, tyre, axle, waist, hood, screen, boot, hatch;
};
constexpr Shape roadShapes[]{{4.74, 1.86, 1.48, .332, 2.79, .931, 1.28, .827, .740, .75},
                             {4.09, 1.76, 1.49, .307, 2.52, .916, 1.07, .732, .175, .455},
                             {4.59, 1.89, 1.69, .356, 2.76, 1.04, 1.22, .765, .215, .524},
                             {5.12, 2.02, 1.89, .389, 3.02, 1.14, 1.43, .684, .133, .30},
                             {5.73, 2.02, 2.49, .372, 3.49, 1.15, .855, .67, .039, .076},
                             {5.68, 2.01, 1.88, .388, 3.61, 1.19, 1.58, .623, 1.898, .113},
                             {4.51, 1.91, 1.33, .338, 2.72, .809, 1.416, .843, .646, .828},
                             {8.35, 2.32, 3.08, .47, 4.79, 1.2, .08, .30, .065, .05},
                             {4.59, 1.89, 1.69, .356, 2.76, 1.04, 1.19, .741, .16, .408},
                             {4.59, 1.89, 1.9, .356, 2.76, 1.04, 1.08, .441, .162, .156}};

constexpr Shape accessible{4.83, 1.895, 1.905, .356, 2.96, 1.038, .922, .625, .122, .188};
constexpr Shape localCab{4.45, 1.765, 1.773, .329, 2.738, .981, 1.101, .598, .141, .223};
constexpr Shape shapeOf(Kind kind) {
    if (kind == CityHire)
        return localCab;
    if (kind == TaxiVan)
        return accessible;
    return roadShapes[kind >= NearSedan ? kind - NearSedan : uint32_t(kind)];
}

// The low byte is the same finish consumed by the renderer. On glass,
// lights and wheels the seven free bits above the tint flag name a pane,
// optical assembly or spoke pattern. The lamp grid still sees lamp/beacon.
constexpr Finish enamel = static_cast<Finish>(27), plated = static_cast<Finish>(28),
                 alloy = static_cast<Finish>(29), vent = static_cast<Finish>(31);
constexpr Paint skin{0x1ffffff, enamel}, bright{0xdce0e1, plated}, grille{0x252626, vent};
constexpr Paint tagged(Paint color, unsigned part) {
    return {color.rgb | (part << 25), color.finish};
}
constexpr Paint screen = tagged(pane, 1), backlight = tagged(pane, 2), doorGlass = tagged(pane, 3),
                privacyGlass = tagged(pane, 4), busGlass = tagged(pane, 5);

// One aperture always spans the whole unit square, even on a raked door
// or a narrowing screen. Different sections of a lamp can share its UVs.
void aperture(Builder& b, Vec3 a, Vec3 c, Vec3 d, Vec3 e, Paint paint, double start = 0., double end = 1.) {
    auto n = unit(cross(c - a, e - a));
    auto& mesh = b.meshes.back();
    auto i = uint32_t(mesh.vertices.size());
    b.vertex(a, n, start, 0, paint);
    b.vertex(c, n, end, 0, paint);
    b.vertex(d, n, end, 1, paint);
    b.vertex(e, n, start, 1, paint);
    mesh.indices.insert(mesh.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
}

// Consolidate coincident points only on the drawn sheet metal. Keep
// creases, reveals and brightwork separate. Corner weights make a
// triangulated bonnet shade like the original continuous surface.
void pressPanels(Landmark& mesh) {
    std::map<std::array<float, 3>, Vec3> normals;
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        auto at = [&](int k) -> auto& { return mesh.vertices[mesh.indices[i + (k % 3)]]; };
        if (at(0).material != enamel)
            continue;
        for (int k = 0; k < 3; ++k) {
            auto& v = at(k);
            auto edge = [&](int j) {
                auto& p = at(j);
                return unit(Vec3{p.x - v.x, p.y - v.y, p.z - v.z});
            };
            double weight = std::acos(std::clamp(dot(edge(k + 1), edge(k + 2)), -1., 1.));
            auto& sum = normals[{v.x, v.y, v.z}];
            sum = sum + Vec3{v.nx, v.ny, v.nz} * weight;
        }
    }
    for (auto& v : mesh.vertices) {
        if (v.material != enamel)
            continue;
        auto n = normals.at({v.x, v.y, v.z});
        if (dot(n, n) < .001)
            continue;
        n = unit(n);
        if (dot(n, {v.nx, v.ny, v.nz}) > .82) {
            v.nx = float(n.x);
            v.ny = float(n.y);
            v.nz = float(n.z);
        }
    }
}

// Raised bead, rounded shoulder, tread and an inset alloy wheel. Only the
// exposed face carries the radial pattern. The bottom flattens under load.
void wheel(Builder& b, double x, double z, double r, unsigned spokes) {
    constexpr int steps = 24;
    double side = x > 0 ? 1. : -1.;
    auto point = [&](int k, double radius, double depth) {
        double a = k * (2 * pi / steps) * side;
        return Vec3{x + side * depth, std::max(-.009, r * (.982 + radius * std::cos(a))),
                    z + r * radius * std::sin(a)};
    };
    auto& mesh = b.meshes.back();
    auto begin = uint32_t(mesh.vertices.size());
    auto face = [&](Vec3 p) {
        b.vertex(p, east * side, (p.z - z) / r, p.y / r - .982, tagged({0x898b8c, alloy}, spokes));
    };
    face(point(0, 0, -.003));
    for (int i = 0; i < steps; ++i)
        face(point(i, .931, 0));
    for (int i = 0; i < steps; ++i) {
        auto ia = begin + 1 + i, ib = begin + 1 + (i + 1) % steps;
        mesh.indices.insert(mesh.indices.end(), {begin, ia, ib});
        b.quad(point(i + 1, .931, 0), point(i, .931, 0), point(i, 1, -.034), point(i + 1, 1, -.034), rubber);
        b.quad(point(i + 1, 1, -.034), point(i, 1, -.034), point(i, 1, -.65 * r), point(i + 1, 1, -.65 * r),
               rubber);
    }
    // A circular back face also closes the patch below the rocker.
    for (int i = 0; i < steps; i += 2)
        b.triangle(point(i + 2, 1, -.65 * r), point(i, 1, -.65 * r), point(i, 0, -.65 * r), rubber);
}

// A section of the body in plan, starting at the nose and going around
// the left flank. Entry and exit of each curved corner are shared with
// the straight panels. The bonnet drops ahead of the front wings.
using Rim = std::array<Vec3, 16>;
Rim rim(double half, double y, double nose, double rear, double rx, double rz, double drop = 0) {
    Rim out;
    for (int j = 0; j < 4; ++j)
        for (int k = 0; k < 4; ++k) {
            double t = -(j + 1) * pi * .5 - k * pi / 6;
            bool front = j == 0 || j == 3;
            out[j * 4 + k] = {(j < 2 ? -1 : 1) * (half - rx) + rx * std::cos(t),
                              y - (front ? drop * std::sin(t) * std::sin(t) : 0.),
                              (front ? nose + rz : rear - rz) + rz * std::sin(t)};
        }
    return out;
}
void skirt(Builder& b, const Rim& low, const Rim& high, Paint paint, bool skipSides = false) {
    for (int i = 0; i < 16; ++i) {
        int j = (i + 1) % 16;
        if (skipSides && j % 8 == 4)
            continue;
        b.triangle(low[i], low[j], high[j], paint);
        b.triangle(low[i], high[j], high[i], paint);
    }
}
void lid(Builder& b, const Rim& rim, Vec3 center, Paint paint) {
    for (int i = 0; i < 16; ++i)
        b.triangle(rim[i], rim[(i + 1) % 16], center, paint);
}

// At each height there are three spans of body between two open wheel
// wells. Loft those spans, then roll both lips of each cutout into the
// wheel tub. The same stations also locate seams and side mouldings.
struct Sill {
    Rim row;
    double reach, innerY, innerReach;
};
struct Bodywork {
    std::array<Sill, 10> levels;
    double frontAxle, rearAxle;
    bool transit;
    double width(double y) const {
        auto p = levels.front().row[3];
        for (auto& l : levels) {
            auto q = l.row[3];
            if (y <= q.y)
                return -std::lerp(p.x, q.x, (y - p.y) / std::max(.001, q.y - p.y));
            p = q;
        }
        return -p.x;
    }
};
Bodywork bodywork(const Shape& shape, bool transit = false) {
    double w = shape.width * .5, z = shape.length * .5, r = shape.tyre;
    double upper = std::max(shape.waist - .117, 2.22 * r);
    double offset = transit ? .155 : 0.;
    Bodywork result{{}, offset - shape.axle * .5, offset + shape.axle * .5, transit};
    for (int i = 0; i < 10; ++i) {
        double a = std::clamp(i - 2, 0, 6) * pi / 12;
        double reach = i >= 8 ? 0. : 1.145 * r * std::cos(a);
        double inner = i >= 8 ? 0. : 1.05 * r * std::cos(a);
        double y = i < 2 ? (.513 + i * .205) * r : i == 9 ? upper : r * (1. + 1.145 * std::sin(a));
        double lip = i < 2 ? y : r * (1. + 1.05 * std::sin(a));
        double tuck = i == 0 ? .075 : i == 1 ? .038 : .019 * std::pow((y - .697 * upper) / (.46 * upper), 2);
        double setback = i == 0 ? .096 : i == 1 ? .039 : .024 * std::pow((y - .475) / .46, 2);
        auto section = rim(w - tuck, y, -z + setback, z - setback, .198, .313);
        if (transit) {
            double inset = i == 0 ? .051 : 0.;
            section = rim(w - inset, y, -z + inset, z - inset, .224, .299);
        }
        result.levels[i] = {section, reach, lip, inner};
    }
    return result;
}

void wings(Builder& b, const Bodywork& shell, const Shape& shape, unsigned spokes) {
    const double w = shape.width * .5, r = shape.tyre, front = shell.frontAxle, rear = shell.rearAxle;
    for (int i = 1; i < 10; ++i) {
        auto& low = shell.levels[i - 1];
        auto& high = shell.levels[i];
        Paint coat = i == 1 ? trim : skin;
        if (!shell.transit || i == 1 || i == 9)
            skirt(b, shell.transit && i == 9 ? shell.levels[1].row : low.row, high.row, coat, true);
        for (double s : {-1., 1.}) {
            auto point = [&](const Sill& l, int j) {
                double z[] = {l.row[3].z,     front - l.reach, front + l.reach,
                              rear - l.reach, rear + l.reach,  l.row[4].z};
                return Vec3{-s * l.row[3].x, l.row[3].y, z[j]};
            };
            for (int j : {0, 2, 4}) {
                int a = j + int(s > 0), c = j + int(s < 0);
                b.quad(point(low, a), point(low, c), point(high, c), point(high, a), coat);
            }
            if (i == 9)
                continue;
            for (int j = 1; j <= 4; ++j) {
                double sign = j % 2 ? -1. : 1., z = j < 3 ? front : rear;
                auto lip = [&](const Sill& l, double depth) {
                    return Vec3{s * (w + depth), l.innerY, z + sign * l.innerReach};
                };
                const auto& a = s * sign > 0 ? high : low;
                const auto& c = s * sign > 0 ? low : high;
                b.triangle(point(a, j), point(c, j), lip(c, .006), coat);
                b.triangle(point(a, j), lip(c, .006), lip(a, .006), coat);
                b.quad(lip(a, .006), lip(c, .006), lip(c, -.72 * r), lip(a, -.72 * r), rubber);
            }
        }
    }
    for (double s : {-1., 1.})
        for (double z : {front, rear})
            wheel(b, s * (w - .016), z, r, spokes);
    b.panel({0, r * .644, 0}, east * (w - .63 * r), aft * (shape.length * .5 - .139), rubber);
}

// Carry the same longitudinal stations through the arch, shoulder and
// belt, so a smooth normal reaches the top of a door without a T-junction.
void shoulderBand(Builder& b, const Bodywork& shell, const Rim& low, const Rim& high) {
    skirt(b, low, high, skin, true);
    for (double side : {-1., 1.}) {
        auto point = [&](const Rim& section, int i) {
            double z[] = {section[3].z, shell.frontAxle, shell.rearAxle, section[4].z};
            return Vec3{-side * section[3].x, section[3].y, z[i]};
        };
        for (int j = 0; j < 3; ++j) {
            int a = j + int(side > 0), c = j + int(side < 0);
            b.quad(point(low, a), point(low, c), point(high, c), point(high, a), skin);
        }
    }
}

void lettering(Builder&, std::string_view, Vec3, Vec3, double, Paint);

void numberPlate(Builder& b, double z, double y, Kind type) {
    bool medallion = type == Taxi || type == TaxiVan;
    double s = z < 0 ? -1. : 1., width = medallion ? .322 : .423;
    face(b, 0, y, z, width + .024, .137, trim);
    unsigned part = (z > 0 ? 2 : 1) + (medallion ? 2 : 0);
    Vec3 p{0, y, z + s * .004}, u = east * (s * width * .5), v = up * .056;
    aperture(b, p - u - v, p + u - v, p + u + v, p - u + v, tagged({0xdadbd1, vent}, part));
}

// The opening is laid into the bumper, with a narrower lower edge and a
// small shadow below the metallic lip. A negative taper reverses the rake.
void intake(Builder& b, double x, double y, double z, double width, double h, double taper, Paint paint) {
    double a = .5 * width - taper, c = .5 * width;
    b.quad({x + a, y - h * .5, z}, {x - a, y - h * .5, z}, {x - c, y + h * .5, z}, {x + c, y + h * .5, z},
           paint);
}
// The lamp follows the nose into the outer wing. The arc is concentric
// with the bumper, with a different rake for each body style. The inner
// edge of the lens is always U=0, including on the opposite side.
void lens(Builder& b, const Shape& shape, double side, double end, double start, double y, double height,
          double tilt) {
    const double w = shape.width * .5, z = shape.length * .5;
    constexpr double columns[]{0., .125, .54, .72, .893, 1.};
    auto p = [&](int i, bool high) {
        double u = columns[i], angle = std::max(0, i - 2) * pi / 6;
        double x = i < 2 ? std::lerp(start, w - .198, u / .54) : w - .198 + .211 * std::sin(angle);
        double rise = y + tilt * u + height * (high ? .5 : -.5) * (i == 0 ? .63 : i == 5 ? .51 : 1.);
        double setback = .024 * std::pow((rise - .475) / .46, 2);
        return Vec3{side * (x - setback * std::sin(angle)), rise,
                    end * (z - .313 + (.325 - setback) * std::cos(angle))};
    };
    for (int i = 0; i < 5; ++i) {
        int a = i + int(side != end), c = i + int(side == end);
        auto paint = end < 0 ? tagged(headlamp, 1) : tagged(tail, 2);
        aperture(b, p(a, false), p(c, false), p(c, true), p(a, true), paint, columns[a], columns[c]);
    }
}
void nose(Builder& b, Kind type, const Shape& shape) {
    const bool cab = type == Hackney, tall = type == Cargo || type == Pickup || type == Utility,
               sport = type == Sport, van = type == TaxiVan, family = type == Compact || type == Taxi;
    double w = shape.width * .5, z = shape.length * .5, y = shape.waist - .272;
    double dam = shape.tyre * .743 + .127;
    double depth = cab ? .408 : tall ? .321 : sport ? .041 : family ? .153 : .196;
    double width = cab ? .667 : tall ? 1.012 : sport ? .591 : family ? .649 : .862;
    double edge = cab || tall ? .022 : sport ? -.061 : .093;
    double cy = std::min(y, shape.waist - .169 - depth * .5);
    auto opening = [&](double x, double h, double outer, double d, double taper) {
        double inner = outer - taper;
        aperture(b, {x + inner, h - d, -z - .016}, {x - inner, h - d, -z - .016},
                 {x - outer, h + d, -z - .016}, {x + outer, h + d, -z - .016}, grille);
    };
    intake(b, 0, cy, -z - .004, width + .049, depth + .044, edge, bright);
    intake(b, 0, cy, -z - .011, width + .021, depth + .021, edge, trim);
    opening(0, cy, .5 * width, .5 * depth, edge);
    if (cab) {
        for (int i = -7; i <= 7; ++i)
            face(b, i * .04, cy, -z - .021, .01, depth - .009, bright);
    } else if (!sport) {
        int rows = tall ? 3 : family ? 2 : 4;
        for (int i = 0; i < rows; ++i) {
            double t = (i + .5) / rows;
            face(b, 0, cy + depth * (t - .5), -z - .02, width - .021 - 2 * (1. - t) * edge,
                 tall ? .026 : .009, tall || i == rows - 1 ? bright : pole);
        }
    }
    // Bumper crease beneath the grille, broken by the plate.
    face(b, 0, dam - .097, -z - .003, 2. * w - .517, .011, trim);
    double lowerHeight = sport ? .189 : .126;
    double lowerWidth = sport ? 1.114 : van ? 1.263 : .986;
    intake(b, 0, dam, -z - .009, lowerWidth + .034, lowerHeight + .025, sport ? -.061 : .067, trim);
    opening(0, dam, lowerWidth * .5, lowerHeight * .5, sport ? -.061 : .067);
    numberPlate(b, -z - .022, dam + .062, type);
    for (double s : {-1., 1.}) {
        if (cab) {
            Vec3 center{.616 * s, y, -z - .026};
            b.tube(center + aft * .062, center, .141, bright, 20);
            auto& mesh = b.meshes.back();
            uint32_t k = uint32_t(mesh.vertices.size());
            for (uint32_t i = 0; i < 20; ++i) {
                double a = i * pi / 10;
                Vec3 p{std::cos(a), -std::sin(a), 0};
                b.vertex(center + p * .141, aft * (-1.), .5 + .5 * p.x, .5 + .5 * p.y, tagged(headlamp, 3));
                if (i >= 2)
                    mesh.indices.insert(mesh.indices.end(), {k, k + i - 1, k + i});
            }
        } else {
            double height = tall ? .186 : van ? .159 : sport ? .096 : .126;
            lens(b, shape, s, -1, width * .5 + .023, y - .048, height, tall ? .029 : .092);
        }
        lens(b, shape, s, 1, tall ? .602 : .424, y + .016, tall ? .171 : .127, .032);
        const double x = w - .277;
        if (!van) {
            intake(b, s * x, dam, -z - .006, sport ? .242 : .171, tall ? .124 : .088, .022, trim);
            face(b, s * x, dam - .009, -z - .011, .088, .012, bright);
        }
        face(b, s * x, dam, z + .006, .121, .029, {0xb42319, clearcoat});
        face(b, s * (w - .34), .5 * (y + dam), z + .006, .007, y - dam - .019, trim);

        face(b, s * (w - .212), .346, z + .013, .126, .049, trim);
    }
    face(b, 0, y + .128, z + .007, tall ? 1.262 : .889, .016, bright);
    face(b, 0, dam - .023, z + .008, 1.074, .048, trim);
    face(b, 0, dam + .044, z + .009, 2. * (w - .34), .007, trim);
    face(b, 0, y + .079, z + .014, .197, .038, trim);
    face(b, 0, y - .049, z + .009, .482, .157, trim);
    numberPlate(b, z + .015, y - .047, type);
}

void hireCar(Builder& b, Kind type, const Shape& shape) {
    bool cab = type == Hackney, local = type == CityHire, van = type == TaxiVan;
    double w = .5 * shape.width;
    for (double side : {-1., 1.}) {
        if (cab)
            continue;
        double door = van ? .467 : -.286;
        if (!local) {
            flank(b, side * (w + .003), .674, door, .545, .179, rubber);
            lettering(b, "TAXI", {side * (w + .007), .674, door}, aft * (-side), .027, body);
        }
        lettering(b, van ? "X 527" : "T 682", {side * (w + .005), .576, van ? -.418 : .398}, aft * (-side),
                  .012, local ? ivory : trim);
        if (van) {
            flank(b, side * (w + .004), .751, 1.555, 1.009, .047, trim);
            flank(b, side * (w + .004), .893, .044, .053, .184, rubber);
        }
    }
    double h = shape.height - .012, z = cab ? -.427 : local ? .21 : -.026;
    if (van) {
        z = -.525;
        b.box({0, h + .039, .471}, .513, .087, 1.194, trim);
        b.taper({0, h + .077, .471}, {0, h + .348, .471}, .506, 1.165, .389, 1.082, ivory);
        for (double side : {-1., 1.}) {
            b.panel({side * .229, h + .211, .471}, aft * (-side * .528), {-.026 * side, .123, 0}, {0x15355a});
            lettering(b, "CITY", {side * .263, h + .211, .471}, aft * (-side), .035, ivory);
        }
    }
    b.box({0, h + .024, z}, .567, .061, .209, rubber);
    b.taper({0, h + .039, z}, {0, h + .167, z}, .524, .203, .458, .139, cab ? amber : ivory);
    for (double s : {-1., 1.}) {
        b.panel({0, h + .105, z + .091 * s}, east * (s * .157), {0, .046, -s * .012}, trim);
        lettering(b, "TAXI", {0, h + .107, z + .107 * s}, east * s, .014, cab ? amber : ivory);
    }
}

void automobile(Builder& b, Kind type) {
    const auto shape = shapeOf(type);
    const double w = shape.width * .5, z = shape.length * .5, h = shape.height, belt = shape.waist;
    bool van = type == Cargo, cab = type == Hackney, saloon = type == Sedan || type == Sport;
    bool lift = type == Utility || type == Taxi || type == Crossover;
    bool upright = van || cab || type == TaxiVan || type == CityHire;
    auto shell = bodywork(shape);
    wings(b, shell, shape, cab ? 12 : type == Sport ? 5 : van || type == TaxiVan ? 8 : lift ? 7 : 10);

    // Belt line, bonnet and boot. Join directly into the glazing recess
    // instead of burying a cabin solid in a closed rectangular hull.
    double front = -z + shape.hood - .019, rear = std::min(z - shape.boot, z - .158);
    auto shoulder = rim(w - .015, belt - .048, -z + .062, z - .044, .192, .278, .057);
    auto rail = rim(w - .043, belt - .021, -z + .185, z - .076, .209, .224, .132);
    auto lower = rim(w - .055, belt - .016, front, rear, .118, .156, .053);
    auto seal = rim(w - .062, belt + .018, front + .027, rear - .031, .099, .121, .044);
    shoulderBand(b, shell, shell.levels.back().row, shoulder);
    shoulderBand(b, shell, shoulder, rail);
    skirt(b, rail, lower, skin);
    skirt(b, lower, seal, trim);
    double taper = cab ? .144 : upright ? .103 : saloon ? .194 : .167;
    auto upper = rim(w - taper, h - .136, front + shape.screen, rear - shape.hatch, .118, .138);
    auto cant =
        rim(w - taper - .051, h - .057, front + shape.screen + .087, rear - shape.hatch - .064, .147, .142);
    auto roof =
        rim(w - taper - .16, h - .015, front + shape.screen + .213, rear - shape.hatch - .147, .164, .142);
    skirt(b, upper, cant, skin);
    skirt(b, cant, roof, skin);
    double roofZ = .5 * (front + shape.screen + rear - shape.hatch);
    lid(b, roof, {0, h, roofZ}, skin);
    // Angle the posts around the glass, preserving a narrow A-pillar.
    for (int i = 0; i < 16; ++i) {
        int j = (i + 1) % 16;
        if (j % 4 == 0)
            continue;
        b.triangle(seal[i], seal[j], upper[j], skin);
        b.triangle(seal[i], upper[j], upper[i], skin);
    }
    aperture(b, seal[15], seal[0], upper[0], upper[15], screen);
    aperture(b, seal[7], seal[8], upper[8], upper[7], van ? skin : backlight);
    auto windshieldAt = [&](double u, double v) {
        auto a = seal[15] * (1. - u) + seal[0] * u, c = upper[15] * (1. - u) + upper[0] * u;
        return a * (1. - v) + c * v + unit(cross(seal[0] - seal[15], upper[15] - seal[15])) * .012;
    };
    for (double u : {.055, .494}) {
        b.beam(windshieldAt(u, .054), windshieldAt(u + .384, .081), .012, .014, trim);
        b.beam(windshieldAt(u + .29, .014), windshieldAt(u + .199, .068), .013, .015, trim);
    }
    const double start = seal[3].z, finish = seal[4].z, mid = .5 * (upper[3].z + upper[4].z);
    double pillar =
        std::clamp(std::lerp(start, finish, van ? .287 : .463), upper[3].z + .156, upper[4].z - .157);
    if (type == Sport || type == Pickup)
        pillar = mid + .014;
    for (double s : {-1., 1.}) {
        auto panel = [&](double a, double c, double lo, double hi, Paint paint) {
            auto point = [s](const Rim& section, double z) {
                return Vec3{-s * section[3].x, section[3].y, z};
            };
            if (s > 0) {
                std::swap(a, c);
                std::swap(lo, hi);
            }
            aperture(b, point(seal, a), point(seal, c), point(upper, hi), point(upper, lo), paint);
        };
        panel(start, pillar - .049, upper[3].z, pillar - .066, s < 0 ? doorGlass : tagged(pane, 8));
        panel(pillar - .049, pillar + .049, pillar - .066, pillar + .038, trim);
        double split = std::lerp(pillar, finish, .624);
        double splitTop = std::lerp(pillar, upper[4].z, .66);
        if ((lift || upright) && !van) {
            panel(pillar + .049, split - .036, pillar + .038, splitTop - .036, privacyGlass);
            panel(split - .036, split + .036, splitTop - .036, splitTop + .036, trim);
            panel(split + .036, finish, splitTop + .036, upper[4].z, privacyGlass);
        } else {
            panel(pillar + .049, finish, pillar + .038, upper[4].z, van ? skin : backlight);
        }
        if (upright) {
            // Vertical clusters straddle the hatch posts on tall bodies.
            int inner = s > 0 ? 8 : 7, outer = s > 0 ? 9 : 6;
            auto at = [&](int i, double v) {
                auto p = seal[i] * (1 - v) + upper[i] * v;
                return p + Vec3{.007 * s, 0, .011};
            };
            double cap = type == CityHire ? .939 : .701;
            int a = s > 0 ? inner : outer, c = s > 0 ? outer : inner;
            aperture(b, at(a, .037), at(c, .037), at(c, cap), at(a, cap), tagged(tail, 4));
        }
        if (!van) {
            // A light-catching edge at the base of the side glazing.
            flank(b, s * (w - .047), belt + .003, .5 * (start + finish), finish - start, .014, bright);
        }
        // Cut lines wrap down the waist towards the rocker. Each span is
        // on the corresponding wing station, including the lower tuck.
        auto shutLine = [&](double z) {
            for (int j = 2; j < 10; ++j) {
                auto point = [&](int k) {
                    auto p = shell.levels[k].row[3];
                    return Vec3{s * (-p.x + .002), p.y, z};
                };
                auto a = point(j - 1), c = point(j);
                b.quad(a + aft * (s * .003), a - aft * (s * .003), c - aft * (s * .003), c + aft * (s * .003),
                       trim);
            }
        };
        double gap = shape.axle * .5 - 1.16 * shape.tyre;
        shutLine(std::clamp(pillar, -gap, gap));
        if (pillar > -.64 * gap)
            shutLine(-.96 * gap);
        if (type != Sport && type != Pickup)
            shutLine(.96 * gap);
        for (double door : {pillar - .143, split - .139}) {
            if (door > pillar && (type == Sport || type == Pickup || van))
                continue;
            double y = belt - .177, x = shell.width(y);
            flank(b, s * (x + .003), y - .014, door, .174, .043, trim);
            b.beam({s * (x + .014), y, door - .087}, {s * (x + .016), y + .007, door + .081}, .024, .029,
                   van || type == TaxiVan ? rubber : bright);
        }
        flank(b, s * (shell.width(shape.tyre) + .004), shape.tyre, .0, gap * 1.98, .037, trim);
        flank(b, s * (shell.width(shape.tyre + .031) + .004), shape.tyre + .031, .0, gap * 1.98, .012,
              bright);
        double y = belt + .047;
        b.beam({s * (w - .105), belt - .023, front + .348}, {s * (w + .062), y + .052, front + .302}, .055,
               .049, trim);
        b.taper({s * (w + .061), y, front + .294}, {s * (w + .095), y + .093, front + .294}, .161, .114, .203,
                .148, trim);
        b.taper({s * (w + .095), y + .088, front + .294}, {s * (w + .089), y + .135, front + .294}, .211,
                .153, .142, .096, skin);
        b.panel({s * (w + .095), y + .067, front + .37}, east * .077, up * .036, bright);
        if (lift) {
            auto a = roof[3], c = roof[4];
            a.x = c.x = s * (w - .333);
            b.beam(a, c, .041, .058, trim);
        }
    }
    if (!van) {
        // Rear wiper on a hatch and high brake lens below the roof.
        auto point = [&](double u, double v) {
            auto a = seal[7] * (1 - u) + seal[8] * u, c = upper[7] * (1 - u) + upper[8] * u;
            return a * (1 - v) + c * v + aft * .012;
        };
        aperture(b, point(.39, .92), point(.61, .92), point(.61, .964), point(.39, .964),
                 {0xaa1814, clearcoat});
        if (!saloon && type != Pickup)
            b.quad(point(.196, .088), point(.571, .069), point(.571, .091), point(.196, .111), trim);
    } else {
        face(b, 0, .5 * (h + belt) - .048, rear - .026, .012, h - belt - .087, trim);
    }
    if (type == Pickup) {
        b.panel({0, belt + .005, z - .955}, aft * .839, east * (w - .131), trim);
        for (double s : {-1., 1.})
            b.box({s * (w - .104), belt + .024, z - .991}, .078, .072, 1.785, skin);
    }
    nose(b, type, shape);
    if (type == Taxi || type == TaxiVan || type == CityHire || cab)
        hireCar(b, type, shape);
    pressPanels(b.meshes.back());
}

void contact(Builder& b, double length, double width, double axle, double shift = 0.) {
    auto& mesh = b.meshes.back();
    uint32_t i = uint32_t(mesh.vertices.size());
    // Two axle centres in the footprint UVs. No extra transparent draws
    // or additional geometry are needed for the four tyre contact patches.
    auto arm = [&](double a) { return uint32_t(std::round(255 * a / (length * .66))); };
    uint32_t axles = arm(.5 * axle - shift) | (arm(.5 * axle + shift) << 8);
    for (auto uv : std::array<Point, 4>{{{-1, -1}, {-1, 1}, {1, 1}, {1, -1}}})
        b.vertex({uv.x * width * .79, .038, uv.z * length * .66}, up, uv.x, uv.z, {axles, shadow});
    mesh.indices.insert(mesh.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
}

// Five-row lettering on destination displays and body stripes. A row is
// emitted as a run of pixels, so each label needs only a few dozen faces.
void lettering(Builder& b, std::string_view label, Vec3 center, Vec3 right, double unit, Paint paint) {
    auto glyph = [](char ch) -> std::string_view {
        switch (ch) {
        case '0':
            return "75557";
        case '3':
            return "71717";
        case '4':
            return "55711";
        case '5':
            return "74717";
        case '6':
            return "74757";
        case '7':
            return "71111";
        case '1':
            return "26227";
        case '2':
            return "71747";
        case '8':
            return "75757";
        case 'A':
            return "25755";
        case 'B':
            return "65656";
        case 'Y':
            return "55222";
        case 'C':
            return "34443";
        case 'D':
            return "65556";
        case 'E':
            return "74647";
        case 'I':
            return "72227";
        case 'L':
            return "44447";
        case 'N':
            return "57775";
        case 'R':
            return "65655";
        case 'O':
            return "75557";
        case 'F':
            return "74644";
        case 'S':
            return "74717";
        case 'T':
            return "72222";
        case 'W':
            return "55572";
        case 'X':
            return "55255";
        default:
            return "00000";
        }
    };
    double base = -.5 * (4 * label.size() - 1) * unit;
    for (char ch : label) {
        auto bitmap = glyph(ch);
        for (int j = 0; j < 5; ++j) {
            int m = bitmap[j] - '0';
            for (int i = 0; i < 3;) {
                if (!(m & (4 >> i))) {
                    ++i;
                    continue;
                }
                int a = i++;
                while (i < 3 && (m & (4 >> i)))
                    ++i;
                Vec3 p = center + right * (base + .5 * (a + i) * unit) + up * ((2 - j) * unit);
                b.panel(p, right * (unit * .5 * (i - a)), up * (unit * .502), paint);
            }
        }
        base += 4 * unit;
    }
}
void destination(Builder& b, double z, double y, bool london, bool bay) {
    face(b, 0, y, z, 1.94, .344, rubber);
    double s = z < 0 ? -1. : 1.;
    Paint led{0xf89221, illuminated};
    if (bay) {
        lettering(b, "LOCAL", {0, y, z + s * .008}, east * s, .051, led);
        return;
    }
    lettering(b, london ? "12" : "88", {-.724 * s, y, z + s * .008}, east * s, .055, led);
    lettering(b, london ? "WEST END" : "CENTRAL", {.211 * s, y, z + s * .008}, east * s, .040, led);
}

// Both decks follow the crown of the front screen. The two ends of
// each wiper lie on the curved glass, clear of the LED destination box.
void panorama(Builder& b, double y, double height, bool lower) {
    auto point = [&](double u, double v) {
        double t = 2. * u - 1.;
        double taper = (.55 - .5 * std::cos(4. * t)) * .011;
        return Vec3{-1.036 * t, y + height * (v - .5) + .052 * t * t,
                    -5.713 + .131 * t * t + .026 * v + taper};
    };
    for (int i = 0; i < 6; ++i) {
        double a = i / 6., c = (i + 1) / 6.;
        aperture(b, point(a, 0), point(c, 0), point(c, 1), point(a, 1), tagged(pane, lower ? 6 : 7), a, c);
        for (double v : {0., 1.}) {
            auto p = point(a, v), q = point(c, v);
            double width = v == 0 ? -.05 : .046;
            auto x = p + up * width, z = q + up * width;
            if (v == 0.)
                b.quad(x, z, q, p, trim);
            else
                b.quad(p, q, z, x, trim);
        }
    }
    if (lower) {
        for (double u : {.041, .504}) {
            auto p = point(u, .095) - aft * .014, q = point(u + .393, .151) - aft * .014;
            b.beam(p, q, .026, .019, trim);
            b.beam(point(u + .304, 0) - aft * .019, p * .47 + q * .53, .026, .025, trim);
        }
    }
}

void bus(Builder& b, bool london, bool leftDoors, bool bay = false) {
    const double roof = london ? 4.34 : 3.09;
    constexpr Shape cityBus{11.12, 2.50, 3.09, .49, 6.03, 1.2, 0, 0, 0, 0};
    auto low = bodywork(cityBus, true);
    wings(b, low, cityBus, london ? 14 : 12);
    auto section = low.levels.back().row;
    auto band = [&](double y, double inset, Paint paint) {
        auto q = rim(1.25 - inset, y, -5.56 + inset, 5.56 - inset, .224, .299);
        skirt(b, section, q, paint);
        section = q;
    };
    band(2.189, 0, trim);
    band(2.81, 0, skin);
    if (london)
        band(4.089, 0, trim);
    auto top = london ? skin : ivory;
    band(roof - .132, .032, top);
    band(roof - .051, .118, top);
    band(roof - .009, .247, top);
    lid(b, section, {0, roof, 0}, top);

    for (double s : {-1., 1.}) {
        bool doors = s == (leftDoors ? -1. : 1.);
        auto glass = [&](double y, double z, double width, double height, bool door = false) {
            Vec3 p{s * 1.261, y, z}, u = aft * (-s * .5 * width), v = up * (.5 * height);
            unsigned bay = unsigned((z + 5.3) * 1.5) + (y > 2. ? 7u : 0u);
            aperture(b, p - u - v, p + u - v, p + u + v, p - u + v,
                     door ? tagged(pane, 9) : tagged(pane, 16u + (bay % 13)));
        };
        flank(b, 1.254 * s, 1.052, 0, 10.49, .054, london ? trim : ivory);
        for (int i = 0; i < 8; ++i) {
            double z = (i - 3.5) * 1.306;
            if (doors && (i == 0 || i == 3)) {
                flank(b, s * 1.257, 1.268, z, 1.31, 2.041, rubber);
                for (double j : {-1., 1.}) {
                    glass(1.277, z + .315 * j, .569, 1.879, true);
                    flank(b, s * 1.266, 1.171, z + .094 * j, .018, .833, {0xb7832a});
                    flank(b, s * 1.264, .877, z + .314 * j, .538, .045, trim);
                    flank(b, s * 1.266, .337, z + .314 * j, .517, .018, ivory);
                }
            } else if (i == 7) {
                flank(b, s * 1.258, 1.64, z, 1.306, 1.134, skin);
                for (int j = 0; j < 12; ++j)
                    flank(b, s * 1.263, 1.265 + j * .069, z, 1.014, .035, trim);
            } else {
                glass(1.628, z, 1.243, 1.067);
                flank(b, s * 1.266, 1.941, z, 1.262, .023, trim);
                flank(b, s * 1.265, .988, z, 1.286, .013, bright);
            }
            if (london) {
                glass(3.444, z, 1.247, 1.172);
                flank(b, s * 1.266, 3.774, z, 1.259, .022, trim);
            }
        }
        for (double z : {-3.86, -1.91, -1.36, 1.79, 4.031}) {
            flank(b, s * 1.255, .679, z, .009, .569, trim);
            flank(b, s * 1.258, .469, z + .072, .081, .033, {0xec9322});
        }
        if (london) {
            // A framed enamel advertisement, with a separate route blind.
            flank(b, s * 1.257, 2.506, .04, 7.851, .532, trim);
            flank(b, s * 1.26, 2.506, .04, 7.779, .481, {0xb14131});
            flank(b, s * 1.262, 2.506, .764 * s, 6.246, .481, {0x1d404f});
            flank(b, s * 1.264, 2.507, 3.067 * s, 1.172, .407, {0x10272d});
            lettering(b, "WEST END", {s * 1.269, 2.506, .045}, aft * (-s), .058, ivory);
            lettering(b, "12", {s * 1.269, 2.513, 3.067 * s}, aft * (-s), .058, ivory);
            for (int j = 0; j < 3; ++j)
                flank(b, s * 1.265, 2.505, s * (2.052 + .069 * j), .036, .481, {0xc88a46});
        } else if (bay) {
            flank(b, s * 1.262, 2.516, .2, 10.044, .353, {0xba272a, steel});
            flank(b, s * 1.264, 2.713, .2, 10.044, .033, whiteSteel);
            flank(b, s * 1.264, 2.501, 3.111, .846, .196, {0xc6beae});
            lettering(b, "SF", {s * 1.266, 2.501, 3.111}, aft * (-s), .031, {0x911922});
        } else {
            flank(b, s * 1.262, 2.397, .2, 10.018, .116, ivory);
            flank(b, s * 1.265, 2.437, .2, 10.018, .034, {0xeda648});
        }
        b.beam({1.134 * s, 2.185, -5.42}, {1.425 * s, 2.187, -5.74}, .053, .056, trim);
        b.taper({1.413 * s, 1.843, -5.735}, {1.426 * s, 2.194, -5.735}, .126, .094, .164, .114, trim);
        // Paired projectors are recessed below the tapered screen skirt.
        auto lamp = [&](double end, double y, double in, double out, double tilt, double h, Paint paint) {
            auto point = [&](double u, double v) {
                double x = std::lerp(in, out, u);
                return Vec3{s * x, y + tilt * u + h * (v - .5) * (.75 + .25 * u), end * (5.591 - .018 * u)};
            };
            double a = s == end ? 0. : 1., c = 1. - a;
            aperture(b, point(a, 0), point(c, 0), point(c, 1), point(a, 1), paint, a, c);
        };
        lamp(-1, .569, .711, 1.051, .152, .232, tagged(headlamp, 5));
        lamp(1, .749, .886, 1.033, .011, .541, tagged(tail, 4));
        face(b, .989 * s, .911, -5.572, .095, .043, amber);
        face(b, .978 * s, 1.064, 5.58, .112, .059, amber);
        face(b, .908 * s, roof - .232, -5.556, .061, .033, ivory);
    }
    face(b, 0, 1.626, -5.564, 2.085, 1.474, trim);
    panorama(b, 1.548, 1.23, true);
    face(b, 0, 1.622, 5.567, 2.046, 1.137, skin);
    for (int i = 0; i < 8; ++i)
        face(b, 0, 1.188 + .076 * i, 5.571, 1.68, .039, trim);
    if (london) {
        face(b, 0, 3.277, -5.567, 2.062, 1.483, trim);
        panorama(b, 3.355, 1.251, false);
        aperture(b, {-1., 2.874, 5.568}, {1., 2.874, 5.568}, {1., 4.017, 5.568}, {-1., 4.017, 5.568},
                 busGlass);
        face(b, 0, 3.45, 5.575, .046, 1.17, trim);
        face(b, 0, 2.766, 5.576, .842, .038, tail);
    }
    b.box({0, .391, -5.57}, 2.031, .107, .118, trim);
    face(b, 0, .412, -5.632, 1.884, .019, pole);
    face(b, 0, .833, -5.57, 1.023, .017, bright);
    for (int j = 0; j < 3; ++j)
        face(b, 0, .514 + j * .046, -5.579, 1.043, .018, trim);
    destination(b, -5.582, 2.413, london, bay);
    destination(b, 5.578, 2.021, london, bay);
    numberPlate(b, -5.594, .683, Shuttle);
    numberPlate(b, 5.581, .64, london ? Hackney : Shuttle);
    for (double z : {-1.973, 2.288}) {
        b.taper({0, roof - .014, z}, {0, roof + .128, z}, 1.662, 1.462, 1.441, 1.263, london ? body : ivory);
        for (int i = -3; i <= 3; ++i)
            b.panel({0, roof + .132, z + i * .148}, aft * .036, east * .541, trim);
    }
    pressPanels(b.meshes.back());
}

// At this range the roof, dark window belt, wheel silhouette, light pairs
// and a strip of body colour do most of the work.
void distantCar(Builder& b, Kind type) {
    bool van = type == VanFar, bus = type >= BusFar, tall = type != SmallFar;
    double w = bus ? 2.5 : tall ? 1.94 : 1.825;
    double d = bus ? 11.12 : van ? 5.73 : tall ? 4.83 : 4.43;
    double h = type == DeckerFar ? 4.34 : bus ? 3.09 : van ? 2.49 : tall ? 1.79 : 1.47;
    double belt = bus ? 1.08 : van ? 1.15 : tall ? 1.04 : .91;
    b.box({0, (belt + .19) * .5, 0}, w, belt - .19, d, body);
    double hood = bus ? 0. : van ? .95 : 1.12;
    double boot = bus || van ? 0. : tall ? .23 : .7;
    double glassD = d - hood - boot;
    double z = (hood - boot) * .5;
    double inset = bus ? .07 : van ? .39 : .59;
    double roofZ = z + (van ? .269 : 0.);
    b.taper({0, belt, z}, {0, h - .108, roofZ}, w - .014, glassD, w - (bus ? .08 : .34), glassD - 2 * inset,
            pane);
    b.box({0, h - .056, roofZ}, w - (bus ? .078 : .35), .115, glassD - 2 * inset, body);
    for (double s : {-1., 1.}) {
        if (type == DeckerFar)
            flank(b, w * .5 * s, 2.513, 0, d, .682, body);
        if (van)
            flank(b, w * .5 * s, 1.805, .955, 3.625, 1.303, body);
        for (double e : {-1., 1.}) {
            flank(b, s * (w * .5 + .01), .289, e * d * .28, bus ? .93 : .595, .574, rubber);
            face(b, s * w * .31, belt - .24, e * (d * .5 + .01), .319, .131, e < 0 ? headlamp : tail);
        }
        if (bus)
            for (int i = -3; i <= 3; ++i)
                flank(b, w * .5 * s, (h + belt) * .5, i * 1.29, .107, h - belt, trim);
    }
}

void lampPost(Builder& b, bool historic) {
    Paint metal = historic ? castIron : pole;
    double h = historic ? 5.22 : 7.84;
    b.tube({0, -.15, 0}, {0, .69, 0}, .156, metal, 8, true);
    b.tube({0, .61, 0}, {0, h, 0}, .077, metal, 7);
    if (historic) {
        b.tube({0, .67, 0}, {0, .77, 0}, .17, metal, 8, true);
        b.tube({0, h - .33, 0}, {0, h - .253, 0}, .127, metal, 8, true);
        b.taper({0, h - .184, 0}, {0, h, 0}, .145, .145, .334, .334, metal);
        b.taper({0, h, 0}, {0, h + .551, 0}, .316, .316, .538, .538, lampLight);
        for (double x : {-1., 1.})
            for (double z : {-1., 1.})
                b.beam({x * .159, h, z * .159}, {x * .272, h + .552, z * .272}, .033, .037, metal);
        b.taper({0, h + .55, 0}, {0, h + .802, 0}, .704, .704, .107, .107, metal);
        b.tube({0, h + .799, 0}, {0, h + .947, 0}, .046, metal, 6, true);
    } else {
        b.tube({0, h - .064, 0}, {0, h + .413, -.55}, .058, metal, 6);
        b.tube({0, h + .413, -.55}, {0, h + .69, -2.33}, .054, metal, 6);
        b.tube({0, h - .495, 0}, {0, h + .516, -1.362}, .034, metal, 5);
        b.taper({0, h + .619, -2.48}, {0, h + .811, -2.399}, .43, .974, .294, .811, metal);
        b.box({0, h + .608, -2.49}, .353, .034, .743, lampLight);
    }
}

// Lamps face approaching traffic (+Z). A shorter near-side post places
// the lights at driver height on left-running streets.
void signal(Builder& b, bool left, bool go) {
    double h = left ? 3.13 : 5.371;
    double x = left ? 0. : -3.654;
    Paint metal = left ? castIron : pole, housing = left ? trim : Paint{0xe59c22, steel};
    b.tube({0, -.14, 0}, {0, .578, 0}, .168, metal, 8, true);
    b.tube({0, .52, 0}, {0, h + .354, 0}, .094, metal, 8, true);
    if (!left) {
        b.tube({0, h + .265, 0}, {x - .193, h + .265, 0}, .072, metal, 6, true);
        b.tube({0, h - .713, 0}, {-.999, h + .253, 0}, .054, metal, 6);
        // Street-name blade and pedestrian call box.
        b.box({-1.081, 3.994, 0}, 2.03, .373, .085, {0x186947, steel});
        for (int i = 0; i < 11; ++i)
            b.panel({-1.8 + i * .136, 3.994, .049}, east * .036, up * (i % 3 ? .087 : .061), ivory);
        b.box({0, 2.596, .14}, .488, .52, .247, housing);
        b.panel({0, 2.596, .267}, east * .206, up * .22, rubber);
    }
    b.box({x, h, .131}, .562, 1.382, .237, housing);
    b.box({x, h, .258}, .495, 1.277, .029, trim);
    for (int i = -1; i <= 1; ++i) {
        double y = h + i * .416;
        bool on = (go ? i == -1 : i == 1);
        Paint light = on ? Paint{go ? 0x0dff8cu : 0xff190au, illuminated} : Paint{0x141d1e};
        b.tube({x, y, .274}, {x, y, .309}, .159, light, 12, true);
        // Open-bottom visor.
        for (int j = -3; j < 3; ++j) {
            auto p = [&](int k, double z) {
                return Vec3{x + .19 * std::sin(k * pi / 6.), y + .19 * std::cos(k * pi / 6.), z};
            };
            b.quad(p(j, .289), p(j, .477), p(j + 1, .477), p(j + 1, .289), trim);
        }
    }
}

// Condensed highway letters. Strokes and the curved counters are real
// silhouettes so close views of these signs survive perspective.
void stopLegend(Builder& b) {
    auto stroke = [&](double x, double y, double scale, std::initializer_list<Point> points) {
        double h = .071 * scale;
        auto at = [&](Point p) { return Vec3{x + p.x * scale, y + p.z * scale, .06}; };
        auto a = points.begin();
        Vec3 p = at(*a++);
        Vec3 prev{};
        for (; a != points.end(); ++a) {
            Vec3 q = at(*a);
            auto n = unit(Vec3{p.y - q.y, q.x - p.x, 0}) * h;
            if (dot(prev, prev) > 0) {
                if (dot(cross(prev, n), aft) > 0)
                    b.triangle(p, p - prev, p - n, ivory);
                else if (dot(cross(prev, n), aft) < 0)
                    b.triangle(p, p + n, p + prev, ivory);
            }
            b.quad(p - n, q - n, q + n, p + n, ivory);
            p = q;
            prev = n;
        }
    };
    auto glyph = [&](char letter, double x, double y, double size) {
        auto line = [&](std::initializer_list<Point> p) { stroke(x, y, size, p); };
        switch (letter) {
        case 'S':
            line({{.218f, .258f},   {.20f, .326f},   {.15f, .385f},   {.081f, .424f},  {0, .435f},
                  {-.083f, .42f},   {-.154f, .38f},  {-.206f, .307f}, {-.216f, .21f},  {-.19f, .14f},
                  {-.117f, .064f},  {.106f, -.05f},  {.184f, -.121f}, {.219f, -.216f}, {.21f, -.312f},
                  {.156f, -.382f},  {.084f, -.426f}, {0, -.435f},     {-.087f, -.42f}, {-.151f, -.38f},
                  {-.206f, -.313f}, {-.23f, -.224f}});
            break;
        case 'T':
            line({{-.286f, .43f}, {.286f, .43f}});
            line({{0, .43f}, {0, -.5f}});
            break;
        case 'O':
            line({{-.235f, .0f},   {-.235f, .194f},  {-.214f, .291f},  {-.168f, .363f},  {-.09f, .418f},
                  {0, .435f},      {.09f, .418f},    {.168f, .363f},   {.214f, .291f},   {.235f, .194f},
                  {.235f, -.194f}, {.214f, -.291f},  {.168f, -.363f},  {.09f, -.418f},   {0, -.435f},
                  {-.09f, -.418f}, {-.168f, -.363f}, {-.214f, -.291f}, {-.235f, -.194f}, {-.235f, 0}});
            break;
        case 'P':
            line({{-.191f, -.5f}, {-.191f, .5f}});
            line({{-.191f, .43f},
                  {.023f, .43f},
                  {.111f, .414f},
                  {.18f, .369f},
                  {.223f, .295f},
                  {.241f, .2f},
                  {.225f, .101f},
                  {.184f, .03f},
                  {.109f, -.021f},
                  {.022f, -.038f},
                  {-.192f, -.038f}});
            break;
        case 'A':
            line({{-.267f, -.485f}, {-.041f, .486f}});
            line({{.267f, -.485f}, {.041f, .486f}});
            line({{-.183f, -.158f}, {.183f, -.158f}});
            break;
        case 'L':
            line({{-.192f, .5f}, {-.192f, -.497f}});
            line({{-.192f, -.43f}, {.237f, -.43f}});
            break;
        case 'W':
            line({{-.278f, .493f}, {-.162f, -.49f}});
            line({{.278f, .493f}, {.162f, -.49f}});
            line({{-.126f, -.49f}, {0, .207f}, {.126f, -.49f}});
            break;
        case 'Y':
            line({{-.244f, .475f}, {.015f, -.076f}});
            line({{.244f, .475f}, {-.015f, -.076f}});
            line({{0, -.023f}, {0, -.497f}});
            break;
        case '-':
            line({{-.183f, 0}, {.183f, 0}});
            break;
        }
    };
    for (int i = 0; i < 4; ++i)
        glyph("STOP"[i], .141 * (i - 1.5), 2.381, .195);
    for (int i = 0; i < 7; ++i)
        glyph("ALL-WAY"[i], .059 * (i - 3), 1.866, .08);
}

// The octagonal board faces approaching drivers (+Z). Extrude a narrow
// silver rim, then the red field and two runs of retroreflective letters.
void octagon(Builder& b) {
    b.tube({0, -.14, 0}, {0, 3.441, 0}, .038, pole, 8, true);
    auto board = [&](double h, double w, double height, double cut) {
        auto plate = [&](double n, double z, Paint paint, bool back) {
            Vec3 center{0, h, z};
            auto point = [&](unsigned i) {
                double t = pi * (i + .5) * .25;
                return center + Vec3{std::copysign(w - n, std::cos(t)) *
                                         (std::abs(std::cos(t)) > .6 ? 1 : (1 - cut / w)),
                                     std::copysign(height - n, std::sin(t)) *
                                         (std::abs(std::sin(t)) > .6 ? 1 : (1 - cut / height)),
                                     0};
            };
            for (unsigned i = 0; i < 8; ++i) {
                Vec3 p = point(i), q = point(i + 1);
                if (back) {
                    b.triangle(center, q, p, paint);
                    b.quad(p, q, q + aft * .019, p + aft * .019, paint);
                } else {
                    b.triangle(center, p, q, paint);
                }
            }
        };
        plate(0, .036, pole, true);
        plate(0, .055, ivory, false);
        plate(.024, .057, {0xc12022}, false);
    };
    board(2.381, .386, .386, .226);
    board(1.866, .265, .096, .059);
    stopLegend(b);
    for (double y : {2.08, 2.672})
        b.tube({0, y, .055}, {0, y, .065}, .012, iron, 6, true);
}

void meter(Builder& b) {
    b.tube({0, -.11, 0}, {0, 1.15, 0}, .038, pole, 8, true);
    Paint enamel{0x333a41, steel};
    b.taper({0, .853, 0}, {0, 1.181, 0}, .137, .122, .282, .188, enamel);
    b.tube({0, 1.18, -.096}, {0, 1.18, .099}, .145, enamel, 12, true);
    b.box({0, 1.207, .101}, .216, .089, .014, trim);
    face(b, 0, 1.207, .109, .163, .058, {0x718a86});
    b.box({0, 1.098, .091}, .157, .064, .018, ivory);
    lettering(b, "468", {0, 1.098, .101}, east, .008, trim);
    b.box({0, 1.038, .094}, .18, .027, .042, {0xd69417});
    b.tube({0, .964, .074}, {0, .964, .137}, .039, iron, 8, true);
    b.box({0, .965, .139}, .052, .023, .012, bright);
}

void hydrant(Builder& b) {
    auto cylinder = [&](double a, double z, double radius, Paint paint, int sides = 10) {
        b.tube({0, a, 0}, {0, z, 0}, radius, paint, sides, true);
    };
    cylinder(-.115, .093, .212, iron);
    cylinder(.088, .722, .161, whiteSteel);
    for (double y : {.132, .663})
        cylinder(y, y + .043, .196, whiteSteel);
    cylinder(.703, .779, .212, body);
    cylinder(.772, .826, .179, body);
    cylinder(.818, .868, .136, body);
    cylinder(.862, .903, .054, iron, 6);
    for (auto side : {aft * -1., east, east * -1.}) {
        auto at = [&](double d) { return up * .492 + side * d; };
        b.tube(at(.103), at(.212), .096, whiteSteel, 8);
        b.tube(at(.205), at(.257), .112, whiteSteel, 8, true);
        b.tube(at(.244), at(.289), .041, iron, 6, true);
    }
}

void bin(Builder& b) {
    constexpr Paint cast{0x274134, steel};
    auto ring = [&](double a, double z, double radius, Paint paint) {
        b.tube({0, a, 0}, {0, z, 0}, radius, paint, 12, true);
    };
    ring(-.09, .119, .299, trim);
    ring(.107, .844, .323, cast);
    ring(.81, .898, .359, cast);
    ring(.893, 1.082, .311, rubber);
    ring(1.074, 1.154, .347, cast);
    ring(1.142, 1.191, .29, cast);
    for (int i = 0; i < 12; ++i) {
        Vec3 p = architecture::ring(i * pi / 6, .318);
        b.beam(p + up * .133, p + up * (i % 3 ? .788 : 1.121), .052, .036, cast);
    }
}

// Side-by-side white name blades can share the same post. Material 32
// reads the segment's actual label from the optional Bay string table.
void blade(Builder& b) {
    b.box({.713, 0, 0}, 1.279, .303, .049, zinc);
    b.box({.041, 0, 0}, .132, .067, .071, iron);
    for (double sign : {-1., 1.}) {
        Vec3 u = east * sign;
        b.panel(east * .713 + aft * (sign * .026), u * .631, up * .144, trim);
        b.panel(east * .713 + aft * (sign * .028), u * .6225, up * .136, {0xe0dfd7, static_cast<Finish>(32)});
    }
}

// San Francisco uses dark housings, a separate pedestrian head, and
// galvanized cantilevers. Each immutable state supplies its own lens.
void baySignal(Builder& b, int state) {
    constexpr double height = 5.473;
    constexpr Paint dark{0x303837, steel};
    constexpr Paint steelwork{0x8d9294, steel};
    b.tube({0, -.14, 0}, {0, .56, 0}, .142, steelwork, 8, true);
    b.tube({0, .39, 0}, {0, height + .426, 0}, .088, steelwork, 8, true);
    b.tube({0, height + .317, 0}, {-3.826, height + .317, 0}, .072, steelwork, 7, true);
    b.tube({0, height - .647, 0}, {-1.644, height + .311, 0}, .044, steelwork, 6);
    double x = -3.43;
    b.box({x, height, .087}, .694, 1.433, .054, dark);
    b.box({x, height, .21}, .429, 1.214, .231, trim);
    for (int j = 0; j < 3; ++j) {
        double y = height + (1 - j) * .397;
        Paint lens = state == j ? Paint{j == 0   ? 0xff2210u
                                        : j == 1 ? 0xff9712u
                                                 : 0x04fa8du,
                                        illuminated}
                                : Paint{0x16191d};
        b.tube({x, y, .319}, {x, y, .348}, .149, lens, 14, true);
        for (int i = -4; i < 4; ++i) {
            auto point = [&](int n, double d) {
                return Vec3{x + .172 * std::sin(n * pi / 7), y + .172 * std::cos(n * pi / 7), d};
            };
            b.quad(point(i, .324), point(i, .583), point(i + 1, .583), point(i + 1, .324), dark);
        }
    }
    b.box({0, 2.537, .148}, .464, .488, .248, dark);
    b.box({0, 2.537, .276}, .409, .429, .022, rubber);
    if (state == 2) {
        // White moving figure. It faces pedestrians on the opposite curb.
        b.tube({0, 2.646, .286}, {0, 2.646, .293}, .031, ivory, 7, true);
        b.beam({0, 2.61, .293}, {-.016, 2.501, .293}, .056, .043, ivory);
        for (double sign : {-1., 1.}) {
            b.beam({-.016, 2.515, .293}, {sign * .071, 2.41, .293}, .033, .024, ivory);
            b.beam({0, 2.59, .293}, {sign * .08, 2.54, .293}, .028, .022, ivory);
        }
    } else {
        Paint hand{0xea5222};
        b.box({0, 2.49, .293}, .164, .137, .012, hand);
        for (int i = 0; i < 4; ++i)
            b.box({(i - 1.5) * .042, 2.596, .293}, .033, .133 - .016 * std::abs(i - 1.5), .012, hand);
        b.beam({-.064, 2.48, .293}, {-.126, 2.558, .293}, .028, .022, hand);
    }
    b.box({0, 1.146, .079}, .148, .317, .079, dark);
    b.tube({0, 1.081, .115}, {0, 1.081, .131}, .045, zinc, 8, true);
}

void bollards(Builder& b) {
    for (double z : {-1.234, 0., 1.234}) {
        b.tube({0, -.105, z}, {0, .773, z}, .087, castIron, 7, true);
        b.tube({0, .648, z}, {0, .708, z}, .09, ivory, 7);
    }
}
} // namespace

bool isStreetVehicle(uint32_t model, uint32_t firstStreetModel) {
    return model < Taxi || (model >= firstStreetModel && model - firstStreetModel < Mast - Taxi);
}

std::vector<Landmark> streetModels() {
    Builder b;
    auto start = [&](std::string_view name) {
        b.name = name;
        b.start();
    };
    start("Metered taxi");
    automobile(b, Taxi);
    contact(b, 4.59, 1.89, 2.76);
    start("Black cab");
    automobile(b, Hackney);
    contact(b, 4.59, 1.89, 2.76);
    start("City bus");
    bus(b, false, false);
    contact(b, 11.12, 2.5, 6.03, .155);
    start("London double-decker");
    bus(b, true, true);
    contact(b, 11.12, 2.5, 6.03, .155);
    for (Kind k : {SmallFar, TallFar, VanFar, BusFar, DeckerFar}) {
        start("Distant road traffic");
        distantCar(b, k);
        contact(b,
                k >= BusFar   ? 11.12
                : k == VanFar ? 5.73
                              : 4.62,
                k >= BusFar ? 2.5 : 1.89, k >= BusFar ? 6.03 : 2.76);
    }
    constexpr std::string_view names[]{"Saloon",    "Hatchback", "Crossover", "SUV",
                                       "Panel van", "Pick-up",   "Coupe"};
    for (uint32_t i = 0; i <= Sport; ++i) {
        start(names[i]);
        automobile(b, Kind(i));
        contact(b, roadShapes[i].length, roadShapes[i].width, roadShapes[i].axle);
    }
    start("Accessible taxi");
    automobile(b, TaxiVan);
    contact(b, accessible.length, accessible.width, accessible.axle);
    start("City hire car");
    automobile(b, CityHire);
    contact(b, localCab.length, localCab.width, localCab.axle);
    start("City bus with left doors");
    bus(b, false, true);
    contact(b, 11.12, 2.5, 6.03, .155);
    start("City bus • San Francisco");
    bus(b, false, false, true);
    contact(b, 11.12, 2.5, 6.03, .155);
    start("Street light");
    lampPost(b, false);
    start("Cast-iron lantern");
    lampPost(b, true);
    for (bool left : {false, true})
        for (bool go : {false, true}) {
            start(go ? "Traffic signal • go" : "Traffic signal • stop");
            signal(b, left, go);
        }
    start("Kerb bollards");
    bollards(b);
    start("Stop sign");
    octagon(b);
    start("Parking meter");
    meter(b);
    start("Fire hydrant");
    hydrant(b);
    start("Sidewalk bin");
    bin(b);
    start("Street name blade");
    blade(b);
    for (int state = 0; state < 3; ++state) {
        start("San Francisco signal");
        baySignal(b, state);
    }
    appendFurniture(b);
    return std::move(b.meshes);
}

namespace {
uint32_t hash(uint32_t n) {
    n = (n ^ (n >> 16)) * 0x7feb352d;
    n = (n ^ (n >> 15)) * 0x846ca68b;
    return n ^ (n >> 16);
}
float fraction(uint32_t seed) {
    return (hash(seed) >> 8) * (1.f / 16777216.f);
}
Point operator+(Point a, Point b) {
    return {a.x + b.x, a.z + b.z};
}
Point operator-(Point a, Point b) {
    return {a.x - b.x, a.z - b.z};
}
Point operator*(Point a, float f) {
    return {a.x * f, a.z * f};
}
float dot2(Point a, Point b) {
    return a.x * b.x + a.z * b.z;
}
float norm2(Point a) {
    return dot2(a, a);
}
float magnitude(Point a) {
    return std::sqrt(norm2(a));
}
Point rightOf(Point d) {
    return {-d.z, d.x};
}
float determinant(Point a, Point b) {
    return dot2(rightOf(a), b);
}

enum City { World, London, NewYork, Paris, Tokyo };
struct Region {
    City city = World;
    bool left = false;
    float kerb() const { return left ? -1.f : 1.f; }
};
Region region(Geo origin) {
    auto in = [&](double south, double north, double west, double east) {
        return origin.lat > south && origin.lat < north && origin.lon > west && origin.lon < east;
    };
    if (in(51.25, 51.72, -.52, .32))
        return {London, true};
    if (in(40.54, 40.92, -74.042, -73.731))
        return {NewYork};
    if (in(48.79, 48.94, 2.21, 2.47))
        return {Paris};
    if (in(35.48, 35.89, 139.48, 139.97))
        return {Tokyo, true};
    // Coarse regional conventions only. Vector tiles have direction tags
    // for one-way streets but no country boundary or driving-side tag.
    bool left = in(49.94, 61, -11, 1.96) || in(29.9, 46.2, 129.6, 146.1) || in(24, 29.9, 122.8, 132.1) ||
                in(-44, -11, 112, 154) || in(-48, -34, 166, 179) || in(5.7, 31.4, 67.9, 92.52) ||
                in(22.1, 22.5, 113.49, 114.48) || in(.72, 6.57, 99.5, 104.39) || in(-11, 5.2, 95, 141.1) ||
                in(6, 20.4, 97.5, 105.2) || in(-35, -17, 14, 35.1) || in(-13, 3, 30, 40.91);
    return {World, left};
}
Look paintCar(Region r, uint32_t seed, bool busLane, bool parked = false) {
    constexpr uint32_t palette[]{0xe2e0d9, 0x252830, 0x8f959d, 0xc2c4c2, 0x393c41, 0x1a1d22, 0x202a40,
                                 0xe6e7e3, 0x464a53, 0xbcbcc4, 0x897e74, 0x283849, 0xeeeee9, 0x2e3136,
                                 0x843431, 0x496271, 0xe1e4e4, 0x6e7175, 0xcfd0ce, 0x171b24, 0x8f999d,
                                 0x2d5265, 0x615e5f, 0x6b2a2e, 0x242d31, 0x988c78, 0x375043, 0xb23c30,
                                 0x505762, 0xe9ece5, 0x7a8185, 0xebe9e1};
    unsigned n = seed % 100;
    if (busLane && n < (r.city == London ? 58u : r.city == World ? 9u : 23u)) {
        if (r.city == London)
            return {Decker, 0xd52025};
        if (r.city == Paris)
            return {Transit, 0x319c9b};
        if (r.city == Tokyo)
            return {LeftBus, 0x5b905c};
        if (r.city == NewYork)
            return {Transit, 0x19558b};
        return {r.left ? LeftBus : Transit, palette[(seed >> 9) & 31]};
    }
    auto m = (seed >> 8) % 100;
    if (!parked) {
        if (r.city == NewYork && m < 31) {
            if (seed & 65536u)
                return {TaxiVan, 0xffb707};
            return {Taxi, 0xffba09};
        }
        if (r.city == London && m < 22)
            return {Hackney, 0x16181e};
        if (r.city == Tokyo && m < 16)
            return {CityHire, m < 13 ? 0x171a22u : 0x487c51u};
        if (r.city == Paris && m < 7)
            return {CityHire, m < 5 ? 0x17191cu : 0xdddfe1u};
    }
    auto rgb = palette[(seed >> 18) & 31];
    if (n < 26)
        return {Sedan, rgb};
    if (n < 53)
        return {(r.city == NewYork && (seed & 1)) ? Utility : Compact, rgb};
    if (n < 80)
        return {Crossover, rgb};
    if (n < 91)
        return {Cargo, n < 89 ? 0xe1e2deu : rgb};
    if (n < 97)
        return {r.city == NewYork ? Pickup : Utility, rgb};
    return {Sport, rgb};
}

struct Knot {
    Point center, dir;
    float s;
};
struct Road {
    uint32_t first, count, seed;
    float half, length;
    bool oneWay, fast, singleLane{};
    shibuya::Arm approach{};
    float pivot{};
    bool wide() const { return half > 5.3f; } // pavement.glsl lane pitch
    float lane() const { return half * (wide() ? .5f : 1.f); }
};
struct Reach {
    uint32_t road;
    Point middle;
    float radius;
    float start, finish, speed;
    int ordinal, periods;
    bool east;
};


// Use small quadratic transition arcs at a bend. With a 45 degree turn,
// this moves the centreline by less than a metre. The tangent and the
// offset to either lane are continuous even across different OSM ways.
struct Network {
    TileKey key{};
    Region local{};
    float unit{}, vertical{};
    Point junction{};
    std::vector<Knot> knots;
    std::vector<Road> roads;
    std::vector<Reach> blocks;
    std::vector<Prop> props;
    // The 512-square skyline raster is conservative. Its cells can overlap
    // both a wall and a lane. Resolve borderline tyre positions against
    // actual footprint edges via a bounded, tile-local spatial index.
    struct Link {
        uint16_t building, previous;
    };
    std::array<uint16_t, 32 * 32> heads{};
    std::vector<Link> links;
    int bin(float p) const { return std::clamp(int(p * (unit / 16.f) + 16.f), 0, 31); }
    void indexFootprints(const VectorTile& tile) {
        heads.fill(0);
        links.clear();
        for (unsigned i = 0; i < tile.buildings.size(); ++i) {
            const auto& b = tile.buildings[i];
            auto a = b.axes;
            float dx = std::abs(a.x) * a.z + std::abs(a.y) * a.w + .32f;
            float dz = std::abs(a.y) * a.z + std::abs(a.x) * a.w + .32f;
            for (int z = bin(b.center.z - dz); z <= bin(b.center.z + dz); ++z)
                for (int x = bin(b.center.x - dx); x <= bin(b.center.x + dx); ++x) {
                    if (links.size() >= 65535) {
                        links.clear();
                        return;
                    }
                    auto& cell = heads[z * 32 + x];
                    links.push_back({uint16_t(i), cell});
                    cell = uint16_t(links.size());
                }
        }
    }
    bool wall(const VectorTile& tile, Point query) const {
        if (links.empty())
            return true;
        Point p = localPoint(query);
        auto id = heads[bin(p.z) * 32 + bin(p.x)];
        if (!id)
            return true;
        for (; id; id = links[id - 1].previous) {
            auto& b = tile.buildings[links[id - 1].building];
            Point delta = p - Point{b.center.x, b.center.z}, axis{b.axes.x, b.axes.y};
            if (std::abs(dot2(delta, axis)) > b.axes.z + .25f ||
                std::abs(determinant(axis, delta)) > b.axes.w + .25f)
                continue;
            bool inside = false;
            auto loop = tile.points.data() + b.first;
            for (unsigned i = 0, j = b.count - 1; i < b.count; j = i++) {
                Point a = loop[j], v = loop[i] - a, d = p - a;
                if ((a.z > p.z) != (loop[i].z > p.z) && d.x < v.x * d.z / v.z)
                    inside = !inside;
                float t = std::clamp(dot2(d, v) / std::max(1e-8f, norm2(v)), 0.f, 1.f);
                if (norm2(d - v * t) < .25f * .25f)
                    return true;
            }
            if (inside)
                return true;
        }
        return false;
    }
    Pose at(const Road& r, float s, float offset) const {
        auto first = knots.data() + r.first, last = first + r.count - 1;
        auto k = std::upper_bound(first + 1, last, s, [](float d, const Knot& n) { return d < n.s; }) - 1;
        float u = s - k->s, v = k[1].s - s;
        Point dir = k->dir, p = k->center + dir * u;
        auto corner = u < v ? k : k + 1;
        if (corner > first && corner < last && std::min(u, v) < 4.8f) {
            float l = std::min({4.8f, .5f * (corner->s - corner[-1].s), .5f * (corner[1].s - corner->s)});
            float t = .5f + .5f * (s - corner->s) / l;
            if (t > 0 && t < 1) {
                Point a = corner[-1].dir, b = corner->dir;
                p = corner->center + (b * (t * t) - a * ((1 - t) * (1 - t))) * l;
                Point d = a * (1 - t) + b * t;
                dir = d * (1.f / magnitude(d));
            }
        }
        return {p + rightOf(dir) * offset, dir};
    }
    // Positions stay in tile metres until emission. Use the same local
    // inverse Mercator correction as the footprint decoder.
    Point localPoint(Point p) const { return {p.x, p.z * (1 + vertical * p.z)}; }
    int pixel(Point p) const {
        float x = p.x * unit + 256.f, z = p.z * unit + 256.f;
        if (x < 0 || z < 0 || x >= 512.f || z >= 512.f)
            return -1;
        return int(z) * 512 + int(x);
    }
};

constexpr float period = 30.f, acceleration = 3.8f;

// The single packed road record is also the source of the painted kerbs.
// Join compatible ends, then find crossings even where an OSM way has no
// vertex at a junction. The sweep and its memory are bounded for bad tiles.
struct BuilderRoads {
    struct Edge {
        Point a, b, d;
        float length;
        uint32_t index, flags;
        int link[2]{-1, -1}, mark = -1;
        bool used{}, reversed{};
        float west() const { return std::min(a.x, b.x); }
    };
    struct EndPoint {
        uint32_t packed;
        int id;
    };
    struct Mark {
        float distance;
        int prev;
    };
    std::vector<Edge> edges;
    std::vector<EndPoint> ends;
    std::vector<Mark> marks;
    std::vector<int> order;
    std::vector<float> crosses, stops;
    std::vector<Prop> furniture;

    void join() {
        std::sort(ends.begin(), ends.end(), [](EndPoint a, EndPoint b) {
            return a.packed == b.packed ? a.id < b.id : a.packed < b.packed;
        });
        for (size_t i = 0; i < ends.size();) {
            size_t j = i + 1;
            while (j < ends.size() && ends[j].packed == ends[i].packed)
                ++j;
            if (j - i <= 16)
                for (size_t p = i; p < j; ++p) {
                    int a = ends[p].id;
                    auto& incoming = edges[a / 2];
                    if (incoming.link[a & 1] >= 0)
                        continue;
                    int best = -1;
                    float score = .716f;
                    for (size_t q = p + 1; q < j; ++q) {
                        int b = ends[q].id;
                        auto& outgoing = edges[b / 2];
                        if (outgoing.flags != incoming.flags || outgoing.link[b & 1] >= 0)
                            continue;
                        bool reverse = ((a ^ b) & 1) == 0;
                        if (reverse && (incoming.flags & 4096))
                            continue;
                        float c = dot2(incoming.d, outgoing.d) * (reverse ? -1.f : 1.f);
                        if (c > score) {
                            best = b;
                            score = c;
                        }
                    }
                    if (best >= 0) {
                        incoming.link[a & 1] = best;
                        edges[best / 2].link[best & 1] = a;
                    }
                }
            i = j;
        }
    }
    void intersections() {
        order.clear();
        marks.clear();
        for (int i = 0; i < int(edges.size()); ++i)
            if (!(edges[i].flags & 32768))
                order.push_back(i);
        std::sort(order.begin(), order.end(),
                  [&](int a, int b) { return edges[a].west() < edges[b].west(); });
        int budget = 650000;
        auto mark = [&](Edge& e, float s) {
            marks.push_back({std::clamp(s, 0.f, e.length), e.mark});
            e.mark = int(marks.size()) - 1;
        };
        for (size_t i = 0; i < order.size(); ++i) {
            Edge& a = edges[order[i]];
            float east = std::max(a.a.x, a.b.x) + 2;
            for (size_t j = i + 1; j < order.size(); ++j) {
                auto& b = edges[order[j]];
                if (b.west() > east)
                    break;
                if (--budget < 0 || marks.size() > edges.size() * 8)
                    return;
                if (std::min(b.a.z, b.b.z) > std::max(a.a.z, a.b.z) + 2 ||
                    std::max(b.a.z, b.b.z) < std::min(a.a.z, a.b.z) - 2)
                    continue;
                float cross = determinant(a.d, b.d);
                if (std::abs(cross) < .726f)
                    continue;
                Point q = b.a - a.a;
                float x = determinant(q, b.d) / cross, y = determinant(q, a.d) / cross;
                if (x < -1 || x > a.length + 1 || y < -1 || y > b.length + 1)
                    continue;
                mark(a, x);
                mark(b, y);
            }
        }
    }
    void kerbs(Network& net, const Road& r, const VectorTile& tile, bool east) {
        if (r.fast)
            return;
        auto occupied = [&](float s, float gap) {
            auto c = std::lower_bound(crosses.begin(), crosses.end(), s - gap);
            return c != crosses.end() && *c < s + gap;
        };
        auto place = [&](Pose p, Kind kind) {
            int i = net.pixel(p.center);
            if (i < 0 || tile.ground[4 * i] > 219 || tile.ground[4 * i + 1] > 25 || tile.surface[i] >> 21)
                return;
            net.props.push_back({p, {kind, 0}, east});
        };
        float side = net.local.kerb();
        bool urban = tile.buildings.size() > 90;
        bool old = net.local.city == Paris || (net.local.city == London && !r.wide());
        if (urban) {
            float spacing = r.half > 5 ? 31 : 42;
            if (r.singleLane)
                spacing *= 2;
            float d = spacing * (.2f + .6f * float(r.seed & 255u) / 255.f);
            for (float sign = r.singleLane ? side : 1.f; d < r.length - 4;
                 d += spacing, sign = r.singleLane ? side : -sign) {
                if (occupied(d, 14))
                    continue;
                auto p = net.at(r, d, sign * (r.half + .79f));
                p.front = rightOf(p.front) * -sign;
                place(p, old ? Lantern : Mast);
            }
        }
        for (float s : stops)
            for (float sign : {1.f, -1.f}) {
                if (sign < 0 && r.oneWay)
                    break;
                if (s - sign * 10.9f < 0 || s - sign * 10.9f > r.length)
                    continue;
                auto p = net.at(r, s - sign * 10.9f, side * sign * (r.half + .68f));
                p.front = p.front * sign;
                place(p, net.local.left ? LeftStop : Stop);
                if (urban && r.half >= 5.f && s + sign * 12.1f >= 0 && s + sign * 12.1f <= r.length) {
                    auto q = net.at(r, s + sign * 12.1f, side * sign * (r.half + .38f));
                    place(q, Posts);
                }
            }
        // Keep furniture outside the ramp, clear of the lamp and in a
        // narrow service strip that leaves the walking line unobstructed.
        if (urban && net.local.city != World && r.approach == shibuya::Arm::none) {
            auto propose = [&](float d, float sign, uint32_t seed) {
                if (d < 2 || d > r.length - 2 || occupied(d, 14) || furniture.size() >= 8192)
                    return;
                auto city = net.local.city;
                Kind kind;
                uint32_t tint = 0;
                if (city == London) {
                    kind = seed % 7 == 1 ? PillarBox : WestminsterBin;
                    tint = seed & 8u ? 0xbc2227 : 0xab1820;
                } else if (city == NewYork) {
                    kind = seed & 1u ? ManhattanHydrant : ManhattanBasket;
                } else if (city == Paris) {
                    kind = seed % 3 == 1 ? ParisBasket : ParisPosts;
                    tint = kind == ParisBasket ? 0x537e4b : seed & 8u ? 0x513732 : 0x342f2c;
                } else {
                    if (r.half < 4 && seed % 3)
                        return;
                    kind = TokyoGuard;
                    tint = seed & 8u ? 0x23483e : 0x264f48;
                }
                bool rail = kind == ParisPosts || kind == TokyoGuard;
                auto p = net.at(r, d, sign * (r.half + (rail ? .39f : .535f)));
                if (!rail)
                    p.front = rightOf(p.front) * (kind == PillarBox ? sign : -sign);
                furniture.push_back({p, {kind, tint}});
            };
            float prev = -99;
            for (float s : crosses) {
                if (s - prev < 5)
                    continue;
                prev = s;
                for (float sign : {1.f, -1.f}) {
                    if (r.singleLane && sign < 0)
                        break;
                    uint32_t key = hash(r.seed + unsigned(s * 4) * 2 + unsigned(sign > 0));
                    propose(s + sign * (16 + 4 * fraction(key)), sign * side, key);
                }
            }
            for (float d = 35 + fraction(r.seed) * 32; d < r.length - 18; d += 62) {
                uint32_t key = hash(r.seed + unsigned(d));
                if (!occupied(d, 28))
                    propose(d, r.singleLane || (key & 4u) ? side : -side, key);
            }
        }
        // A curbside parking lane on minor one-way streets. Keep crossings
        // and their sight lines clear, and leave gaps between small groups.
        if (urban && r.oneWay && r.half < 4) {
            float s = 6 + fraction(r.seed) * 3;
            for (unsigned i = 1; s < r.length - 6; ++i, s += 6.65f) {
                uint32_t seed = hash(r.seed + 61 * i);
                if (occupied(s, 11) || seed % 5 == 0 || hash(r.seed + i / 5) % 4 == 1)
                    continue;
                auto p = net.at(r, s, side * (r.half - 1.32f));
                net.props.push_back({p, paintCar(net.local, seed, false, true)});
            }
        }
    }

    bool throughLane(const Network& net, const Road& r, const VectorTile& tile) const {
        if (r.half >= 4 || tile.buildings.size() <= 90)
            return true;
        // A short residential stub meeting another carriageway has no
        // continuation, and often only room for a parking aisle. Leave
        // parked cars along it instead of spawning into a live junction.
        if (r.length < (r.oneWay ? 130 : 95) && !crosses.empty() &&
            (crosses.front() < 11 || crosses.back() > r.length - 11))
            return false;
        // On narrow streets the map can put a shop or station footprint
        // across the sole through lane. Keep that entire lane clear, even
        // where individual wheels momentarily fit between raster cells.
        if (!r.oneWay)
            return true;
        for (float d = 1; d < r.length; d += 2.8f) {
            auto p = net.at(r, d, -net.local.kerb() * r.half * .5f);
            for (float x : {-.98f, 0.f, .98f}) {
                int i = net.pixel(p.center + rightOf(p.front) * x);
                if (i >= 0 && (tile.surface[i] >> 21 || tile.ground[4 * i + 1] >= 32))
                    return false;
            }
        }
        return true;
    }

    void route(Network& net, const VectorTile& tile, int start) {
        auto& initial = edges[start / 2];
        uint32_t flags = initial.flags;
        auto& line = tile.streets[initial.index];
        uint32_t seed = hash(line.seed ^ (initial.reversed ? line.b : line.a));
        Road r{uint32_t(net.knots.size()), 0, seed, (flags & 4095) * .005f, 0, bool(flags & 4096),
               bool(flags & 32768)};
        int end = start;
        crosses.clear();
        while (end >= 0 && !edges[end / 2].used) {
            auto& edge = edges[end / 2];
            bool reverse = end & 1;
            r.singleLane |= bool((edge.flags ^ tile.streets[edge.index].traits) & 4096);
            edge.used = true;
            net.knots.push_back({reverse ? edge.b : edge.a, edge.d * (reverse ? -1.f : 1.f), r.length});
            for (int m = edge.mark; m >= 0; m = marks[m].prev) {
                float s = marks[m].distance;
                crosses.push_back(r.length + (reverse ? edge.length - s : s));
            }
            r.length += edge.length;
            end = edge.link[1 - (end & 1)];
            if (end < 0 || edges[end / 2].used)
                net.knots.push_back({reverse ? edge.a : edge.b, net.knots.back().dir, r.length});
        }
        if (r.length < 40 || r.length > 12000 || net.blocks.size() > 10000 || net.props.size() > 24000) {
            net.knots.resize(r.first);
            return;
        }
        r.count = uint32_t(net.knots.size()) - r.first;
        auto a = net.knots[r.first].center, b = net.knots.back().center;
        bool east = std::abs(a.x - b.x) > std::abs(a.z - b.z);
        std::sort(crosses.begin(), crosses.end());
        stops.clear();
        if (!r.fast && (r.length > 130 || r.half >= 5.f))
            for (float s : crosses)
                if (stops.empty() || s - stops.back() > 69)
                    stops.push_back(s);
        float speed =
            r.fast ? 19.f + 5 * fraction(seed) : (r.half >= 5 ? 9.76f : 7.16f) + .82f * fraction(seed);
        int ordinal = 0;
        auto add = [&](float start, float finish, bool regulated) {
            int n = regulated
                        ? std::max(1, int(std::ceil((finish - start) / (speed * (period - acceleration)))))
                        : 0;
            float mid = (start + finish) * .5f;
            auto p = net.at(r, std::clamp(mid, 0.f, r.length), 0);
            net.blocks.push_back({uint32_t(net.roads.size()), p.center, (finish - start) * .5f + 37, start,
                                  finish, speed, ordinal, n, east});
            ordinal += n;
        };
        if (!throughLane(net, r, tile)) {
            stops.clear();
        } else if (stops.empty()) {
            for (float s = 0; s < r.length; s += 165)
                add(s, std::min(r.length, s + 165), false);
        } else {
            float start = std::min(-34.f, stops.front() - 68.f);
            for (float s : stops) {
                add(start, s, true);
                start = s;
            }
            add(start, std::max(r.length + 34, start + 68), true);
        }
        if (net.key == shibuya::key && r.singleLane && r.oneWay) {
            for (uint32_t k = r.first + 1; k + 1 < r.first + r.count; ++k) {
                auto& knot = net.knots[k];
                r.approach = shibuya::approach(net.localPoint(knot.center) - net.junction, knot.dir);
                if (r.approach == shibuya::Arm::none)
                    continue;
                r.pivot = knot.s;
                break;
            }
        }
        net.roads.push_back(r);
        kerbs(net, r, tile, east);
    }

    void build(Network& net, const VectorTile& tile) {
        net.key = tile.key;
        net.local = region(tile.origin);
        if (net.key == shibuya::key)
            net.junction = shibuya::origin(tile.origin);
        net.unit = float(vectorGroundSide / tile.span);
        net.vertical = float(.5 * std::tan(tile.origin.lat * rad) / radius);
        net.indexFootprints(tile);
        net.knots.clear();
        net.roads.clear();
        net.blocks.clear();
        net.props.clear();
        furniture.clear();
        edges.clear();
        ends.clear();
        auto decode = [&](uint32_t packed) {
            float step = float(tile.span / 32768.);
            return Point{(float(packed & 65535u) - 24576) * step, (float(packed >> 16) - 24576) * step};
        };
        for (uint32_t i = 0; i < tile.streets.size(); ++i) {
            auto& s = tile.streets[i];
            // No paths, service alleys, railway lines or airfield pavement.
            if ((s.traits & 4095) < 760 || (s.traits & 0x6000u))
                continue;
            Point a = decode(s.a), b = decode(s.b);
            float distance = magnitude(b - a);
            if (distance < .015f)
                continue;
            int id = int(edges.size() * 2);
            ends.push_back({s.a, id});
            ends.push_back({s.b, id + 1});
            auto flags = s.traits & 65535u;
            // A two-lane collector can split into two one-way roads.
            // Follow each direction through the split, retaining just the
            // painted half that permits travel in that direction.
            if ((flags & 4095) == 1000 && !(flags & (4096 | 32768))) {
                flags |= 4096;
                ends.push_back({s.b, id + 2});
                ends.push_back({s.a, id + 3});
                edges.push_back({a, b, (b - a) * (1.f / distance), distance, i, flags});
                std::swap(a, b);
            }
            edges.push_back({a, b, (b - a) * (1.f / distance), distance, i, flags});
            edges.back().reversed = bool((flags ^ s.traits) & 4096);
        }
        join();
        intersections();
        for (int i = 0; i < int(edges.size()); ++i) {
            auto& e = edges[i];
            if (e.used)
                continue;
            if (e.link[0] < 0)
                route(net, tile, i * 2);
            else if (e.link[1] < 0 && !(e.flags & 4096))
                route(net, tile, i * 2 + 1);
        }
        // Closed loops have no free end.
        for (int i = 0; i < int(edges.size()); ++i)
            if (!edges[i].used)
                route(net, tile, i * 2);
        installFurniture(net.props, furniture, tile);
    }
};
} // namespace

namespace street {
Look bayCar(uint32_t seed, bool parked) {
    // Local cars share the paint and model conventions of the streamed
    // fleet. More crossovers and pickups, fewer small hatchbacks.
    auto look = paintCar({}, seed, false, parked);
    if (look.kind == Compact && (seed & 1u))
        look.kind = (seed & 2u) ? Utility : Pickup;
    if (!parked && seed % 61 == 5)
        return {Taxi, 0xe3ac27};
    return look;
}
float axle(Kind type) {
    return type == BayBus || type == Transit || type == LeftBus || type == Decker ? 6.03f
                                                                                  : float(shapeOf(type).axle);
}

// Rounded triangle ceilings include the detail layer and contact quad.
// The two fleets share the same outside dimensions at a detail transition.
Dimensions dimensions(Kind kind) {
    if (kind <= Hackney || (kind >= NearSedan && kind <= CityHire)) {
        bool close = kind >= Taxi;
        auto car = shapeOf(kind);
        return {float(car.length), float(car.width), close ? 2304u : 560u};
    }
    if (kind == BayBus || kind == Transit || kind == LeftBus || kind == Decker)
        return {11.12f, 2.5f, 2750};
    if (kind == SmallFar)
        return {4.43f, 1.825f, 54};
    if (kind == TallFar)
        return {4.83f, 1.94f, 54};
    if (kind == VanFar)
        return {5.73f, 1.94f, 58};
    if (kind == BusFar || kind == DeckerFar)
        return {11.12f, 2.5f, 86};
    if (kind == Mast || kind == Posts)
        return {0, 0, 120};
    if (kind == StopSign)
        return {0, 0, 414};
    if (kind == Blade)
        return {0, 0, 32};
    if (kind >= ManhattanHydrant)
        return furnitureSize(kind);
    if (kind >= Red)
        return {0, 0, 624};
    if (kind == Hydrant || kind == Bin)
        return {0, 0, 520};
    if (kind == Lantern)
        return {0, 0, 210};
    return {0, 0, 336};
}
Kind distant(Kind k) {
    switch (k) {
    case Sedan:
    case Compact:
    case Sport:
        return SmallFar;
    case Utility:
    case Crossover:
    case Pickup:
    case Taxi:
    case Hackney:
    case TaxiVan:
    case CityHire:
        return TallFar;
    case Cargo:
    case Shuttle:
        return VanFar;
    case Decker:
        return DeckerFar;
    case Transit:
    case LeftBus:
    case BayBus:
        return BusFar;
    default:
        return k;
    }
}

bool Occupancy::Body::touches(const Body& b) const {
    Point v = p.center - b.p.center;
    float l = half + b.half + side + b.side;
    if (norm2(v) > l * l)
        return false;
    float c = std::abs(dot2(p.front, b.p.front)), s = std::abs(determinant(p.front, b.p.front));
    return std::abs(dot2(p.front, v)) < half + b.half * c + b.side * s &&
           std::abs(determinant(p.front, v)) < side + b.half * s + b.side * c &&
           std::abs(dot2(b.p.front, v)) < b.half + half * c + side * s &&
           std::abs(determinant(b.p.front, v)) < b.side + half * s + side * c;
}
bool Occupancy::accept(Pose p, Dimensions dims) {
    if (used == bodies.size())
        return false;
    Body q{p, dims.length * .5f + .21f, dims.width * .5f + .064f, 0};
    int x = int(p.center.x / 13.f + 512), z = int(p.center.z / 13.f + 512);
    auto index = [](int x, int z) { return (z & 127) * 128 + (x & 127); };
    for (int j = z - 1; j <= z + 1; ++j)
        for (int i = x - 1; i <= x + 1; ++i)
            for (int id = heads[index(i, j)]; id; id = bodies[id - 1].next)
                if (q.touches(bodies[id - 1]))
                    return false;
    auto& head = heads[index(x, z)];
    q.next = head;
    bodies[used++] = q;
    head = used;
    return true;
}
} // namespace street

namespace {
struct PageView {
    const Network* net;
    const VectorTile* tile;
    Float4 origin;
    Point delta;
    Point relative(Point p) const { return {p.x * origin.z + delta.x, p.z + delta.z}; }
    bool dry(Point p, bool road) const {
        int i = net->pixel(p);
        if (i < 0 || tile->ground[4 * i + 1] >= 32)
            return false;
        if (tile->surface[i] >> 21 && (road || net->wall(*tile, p)))
            return false;
        if (!road)
            return true;
        auto id = tile->surface[i] & 65535;
        if (!id)
            return false;
        if (tile->ground[4 * i] > 85)
            return true;
        // A three-to-five metre mask pixel can straddle the kerb and
        // report little asphalt for a valid outer lane. Resolve its
        // centimetre-precision painted edge instead of blinking the car.
        auto& line = tile->streets[id - 1];
        auto decode = [&](uint32_t end) {
            return Point{(float(end & 65535) - 24576) / (64 * net->unit),
                         (float(end >> 16) - 24576) / (64 * net->unit)};
        };
        Point a = decode(line.a), dir = decode(line.b) - a;
        auto v = p - a;
        float t = std::clamp(dot2(v, dir) / norm2(dir), 0.f, 1.f);
        float width = (line.traits & 4095) * .005f;
        return norm2(v - dir * t) < width * width;
    }
    bool clear(Pose p, Dimensions dims) const {
        if (!dry(p.center, true))
            return false;
        Point a = p.front * (dims.length * .465f), b = rightOf(p.front) * (dims.width * .445f);
        if (!dry(p.center + a + b, false) || !dry(p.center + a - b, false) || !dry(p.center - a + b, false) ||
            !dry(p.center - a - b, false))
            return false;
        return dims.length < 7 || (dry(p.center + b, false) && dry(p.center - b, false));
    }
    Geo location(Point p) const {
        double lon = tile->origin.lon + p.x * (360. / (1 << cityZoom)) / tile->span;
        if (lon > 180)
            lon -= 360;
        if (lon < -180)
            lon += 360;
        return {tile->origin.lat - p.z / (radius * rad), lon};
    }
};

struct View {
    const Frame& frame;
    Terrain terrain;
    uint32_t first;
    std::vector<Vehicle>& out;
    Occupancy& occupied;
    size_t limit;
    float agl, range;
    double clock;
    unsigned triangles = 0;

    bool full() const { return out.size() >= limit || triangles + 52 > triangleLimit; }
    // Allow a generous slope envelope here. Terrain sampling is reserved
    // for accepted poses, including vehicles just outside the view whose
    // shadows or headlamps can still reach the visible pavement.
    bool visible(Point d, float pad) const {
        auto r = frame.rightTan, f = frame.forwardTime;
        float depth = d.x * f.x + d.z * f.z - agl * f.y;
        float w = std::abs(d.x * r.x + d.z * r.z);
        float slope = .19f * (std::abs(d.x) + std::abs(d.z));
        float slack = pad * (1.f + r.w) + slope * std::abs(f.y);
        if (depth < -slack || w > depth * r.w + slack)
            return false;
        auto u = frame.upTan;
        float h = std::abs(d.x * u.x + d.z * u.z - agl * u.y);
        return h <= depth * u.w + pad * (1.f + u.w) + slope;
    }

    static bool sparse(uint32_t id, bool large, float r2) {
        float full = large ? 600.f * 600 : 365.f * 365;
        float fraction = large ? 48 : 24;
        return r2 > full && (id & 255u) > std::max(fraction, 255 * full / r2);
    }

    void add(const PageView& page, Pose pose, Look look, uint32_t seed = 0, bool surveyed = false) {
        auto p = page.net->localPoint(pose.center);
        Point d = page.relative(p);
        float dist2 = norm2(d), r2 = dist2 + agl * agl;
        bool motor = look.kind < Mast,
             large = look.kind == Decker || look.kind == Transit || look.kind == LeftBus;
        if (r2 > range * range || !visible(d, large ? 14 : 10))
            return;
        if (motor) {
            // Thin by a stable vehicle id so reordering resident tiles or
            // rotating the camera cannot change the car on a given lane.
            if (sparse(seed, large, r2))
                return;
            if (r2 > (large ? 360 * 360 : 172 * 172))
                look.kind = distant(look.kind);
            else if (look.kind <= Sport && r2 < 105 * 105)
                look.kind = Kind(NearSedan + look.kind);
        }
        auto dims = dimensions(look.kind);
        if (triangles + dims.triangles > triangleLimit || out.size() >= limit)
            return;
        if (motor) {
            float close = .5f * dims.length + 1.05f;
            if (r2 < close * close || (!surveyed && !page.clear(pose, dims)))
                return;
            if (!occupied.accept({d, pose.front}, dims))
                return;
        } else if (!page.dry(pose.center, false))
            return;
        float distance = std::sqrt(dist2);
        float y = 0, pitch = 0, roll = 0;
        if (motor && r2 < 148 * 148) {
            auto ground = contactPlane({p, pose.front}, axle(look.kind), dims.width - .19f, [&](Point at) {
                return float(terrain.surface(page.location(at), distance));
            });
            y = ground.y;
            pitch = ground.pitch;
            roll = ground.roll;
        } else if (look.kind >= ManhattanHydrant) {
            // A pole casts a small contact onto the pavement. Match the
            // local grade. Omit the contact if an irregular surface would
            // require a conspicuously tilted mounting plate.
            auto ground =
                contactPlane({p, pose.front}, std::max(dims.length, .6f), std::max(.55f, dims.width),
                             [&](Point at) { return float(terrain.surface(page.location(at), distance)); });
            y = ground.y;
            if (std::abs(ground.pitch) + std::abs(ground.roll) < .082f) {
                pitch = ground.pitch;
                roll = ground.roll;
            } else {
                y = float(terrain.surface(page.location(p), distance));
                look.rgb |= 0x80000000u;
                if (dims.length > 1.f)
                    return;
            }
        } else {
            y = float(terrain.surface(page.location(p), distance));
        }
        auto h = std::atan2(pose.front.x * page.origin.z, -pose.front.z);
        uint32_t model = look.kind < Taxi ? uint32_t(look.kind) : first + uint32_t(look.kind) - Taxi;
        if (motor) {
            const auto r = page.net->local;
            if (r.left)
                look.rgb |= rightHandDrive;
            if (r.city == London)
                look.rgb |= yellowRearPlate;
            if (r.city == Paris)
                look.rgb |= bluePlateEdge;
            look.rgb |= (seed & 15u) << 24;
        }
        out.push_back(
            {page.origin.x + p.x * page.origin.z, y, page.origin.y + p.z, h, pitch, look.rgb, model, roll});
        triangles += dims.triangles;
    }

    // A green wave on the long and short axes of the street grid. Each
    // crossing is a whole number of cycles away. Consecutive blocks
    // agree on position, velocity and vehicle identity at their join.
    double phase(bool east) const { return clock + 3.85 - (east ? period * .5 : 0.); }
    void fixture(const PageView& page, const Prop& prop) {
        if (page.net->key == shibuya::key &&
            norm2(page.net->localPoint(prop.pose.center) - page.net->junction) < 40 * 40)
            return;
        auto look = prop.look;
        if (look.kind == Stop || look.kind == LeftStop) {
            double u = phase(prop.east) + acceleration;
            if (u - std::floor(u / period) * period < period * .5 - 1.1)
                look.kind = look.kind == Stop ? Go : LeftGo;
        }
        if (look.kind < Mast)
            look.rgb |= parkedCar;
        add(page, prop.pose, look);
    }

    void lane(const PageView& page, const Road& r, const Reach& block, int lane, float offset, float sign,
              bool buses, float nearest2) {
        uint32_t seed = hash(r.seed + uint32_t(lane) * 913);
        auto car = [&](float s, uint32_t id, bool eligible) {
            if (s < 0 || s >= r.length || sparse(id, eligible && buses, nearest2))
                return;
            auto p = page.net->at(r, s, offset);
            p.front = p.front * sign;
            auto look = paintCar(page.net->local, id, eligible && buses);
            add(page, p, look, id);
        };
        if (!block.periods) {
            // Segmenting a long road for culling must not reset its clock.
            float gap = (r.fast ? 64.f : r.half >= 5 ? 31.f : 54.f) * (1.f + .24f * fraction(seed));
            double t = clock * block.speed / gap + fraction(seed + 81);
            double q = std::floor(t);
            float s = float(t - q) * gap;
            float a = sign > 0 ? block.start : r.length - block.finish;
            float b = sign > 0 ? block.finish : r.length - block.start;
            int i = int(std::floor((a - s) / gap));
            for (; s + i * gap < b; ++i) {
                uint32_t id = hash(seed + uint32_t(int64_t(q) - i));
                float d = s + i * gap + fraction(id) * gap * .28f;
                if (d >= a && d < b)
                    car(sign > 0 ? d : r.length - d, id, id % 3 == 1);
            }
            return;
        }
        int count = r.wide() ? 4 : r.half >= 5 ? 3 : 2;
        float length = block.finish - block.start;
        float speed = block.speed;
        float travel = length / speed;
        float hold = length - .5f * speed * acceleration;
        float duration = period * block.periods;
        // On long blocks a second platoon starts before the first one
        // leaves the downstream gate. Spend excess time cruising, rather
        // than parking two queues on top of one another. The cubic keeps
        // the original crossing and braking velocities at its endpoints.
        float cruise = travel - acceleration;
        float slack = block.periods > 1 ? std::max(0.f, duration - 18.f - travel) : 0;
        int ordinal = sign > 0 ? block.ordinal : -block.ordinal - block.periods;
        float lag = 1.07f + fraction(seed) * .31f;
        // A standing clearance plus a time delay keeps a real gap in a
        // queue. Increase the first gap on a possible bus lane.
        for (int j = 0; j < count; ++j) {
            float behind = j == 0 ? 0.f : 7.84f * j + (buses ? 3.f : 0.f);
            double t = phase(block.east) - fraction(seed + 1) * .916 - j * lag;
            double cycle = std::floor(t / period);
            for (int k = 0; k < block.periods; ++k) {
                float u = float(t - cycle * period) + k * period;
                float s;
                if (u < cruise + slack) {
                    float t = u / (cruise + slack);
                    s = speed * (u - slack * t * t * (3 - 2 * t));
                } else if (u < travel + slack) {
                    float dt = travel + slack - u;
                    s = hold - .5f * speed / acceleration * dt * dt;
                } else if (u < duration - acceleration)
                    s = hold;
                else {
                    float dt = u - duration + acceleration;
                    s = hold + .5f * speed / acceleration * dt * dt;
                }
                uint32_t id = hash(seed + uint32_t(int64_t(cycle) - k - ordinal) * 1039 + uint32_t(j) * 317);
                car(sign > 0 ? block.start + s - behind : block.finish - s + behind, id, j == 0);
            }
        }
    }
    void drive(const PageView& page, const Reach& block) {
        const auto& road = page.net->roads[block.road];
        if (road.approach != shibuya::Arm::none) {
            for (auto car : shibuya::cars(road.approach, clock)) {
                float s = road.pivot + car.distance;
                if (s < 0 || s >= road.length || s < block.start || s >= block.finish)
                    continue;
                auto pose = page.net->at(road, s, -.5f * road.lane());
                if (std::abs(car.distance) < 63.f) {
                    pose.center = pose.center - page.net->junction;
                    pose = shibuya::align(road.approach, car.distance, pose);
                    pose.center = pose.center + page.net->junction;
                }
                auto seed = hash(road.seed + car.sequence);
                add(page, pose, paintCar(page.net->local, seed, car.bus), seed,
                    std::abs(car.distance) < 63.f);
            }
            return;
        }
        float pitch = road.lane() * page.net->local.kerb();
        int n = road.wide() ? 4 : 2;
        float nearest = std::max(0.f, magnitude(page.relative(block.middle)) - block.radius);
        float nearest2 = nearest * nearest + agl * agl;
        for (int i = 0; i < n; ++i) {
            if (road.singleLane && i < n / 2)
                continue;
            if (road.oneWay && !road.fast && ((n == 4 && i == 0) || (road.half < 4 && i == 1)))
                continue;
            float offset = (i - .5f * (n - 1)) * pitch;
            float dir = road.oneWay || i >= n / 2 ? 1.f : -1.f;
            bool buses = !road.fast && road.half >= 5 && (i == n - 1 || (!road.oneWay && i == 0));
            lane(page, road, block, i, offset, dir, buses, nearest2);
        }
    }
};
} // namespace

struct StreetLife::Cache {
    std::array<Network, citySlots> pages;
    BuilderRoads builder;
    Occupancy occupied;
    struct Work {
        unsigned slot;
        int index;
    };
    std::array<std::vector<Work>, 8> jobs;
};

StreetLife::StreetLife() = default;
StreetLife::~StreetLife() = default;

void StreetLife::sample(const CityStream& cities, const CityMap& city, const Frame& frame, Terrain terrain,
                        uint32_t firstStreetModel, std::vector<Vehicle>& out) {
    if (frame.site.w != 4 || !std::isfinite(frame.forwardTime.w))
        return;
    auto eye = geographic(frame.camera);
    float agl = std::max(0.f, float(eye.alt - terrain.surface(eye)));
    if (agl > 2050)
        return;
    if (!cache)
        cache = std::make_unique<Cache>();
    auto& work = *cache;
    for (auto& group : work.jobs)
        group.clear();
    work.occupied.clear();
    float range = std::min(2100.f, 1330.f + .385f * agl);
    float flatRange = std::sqrt(range * range - agl * agl);
    View view{frame, terrain, firstStreetModel,   out, work.occupied, out.size() + instanceLimit,
              agl,   range,   frame.forwardTime.w};
    std::array<PageView, citySlots> pages{};
    for (unsigned i = 0; i < citySlots; ++i) {
        auto m = city.transform[i];
        auto& e = cities.entries()[i];
        if (m.w < .38f || !e.tile || e.tile->streets.empty())
            continue;
        const auto& tile = *e.tile;
        auto& page = pages[i];
        auto& net = work.pages[i];
        page = {&net, &tile, m, {m.x - frame.site.x, m.y - frame.site.y}};
        float radius = .716f * float(tile.span);
        if (norm2(page.delta) > (flatRange + radius) * (flatRange + radius) ||
            !view.visible(page.delta, radius + 12))
            continue;
        if (net.key != e.key)
            work.builder.build(net, tile);
        if (net.key == shibuya::key && agl < 320.f) {
            for (auto signal : shibuya::heads) {
                auto kind = shibuya::green(signal.from, view.clock) ? LeftGo : LeftStop;
                view.add(page, {net.junction + signal.position, signal.facing}, {kind, 0});
            }
        }
        for (int j = 0; j < int(net.blocks.size()); ++j) {
            auto& block = net.blocks[j];
            auto d = page.relative(block.middle);
            float reach = flatRange + block.radius;
            if (norm2(d) > reach * reach || !view.visible(d, block.radius + 12))
                continue;
            float distance = std::max(0.f, magnitude(d) - block.radius * .74f);
            unsigned bin = std::min(7u, unsigned(distance * (1.f / 168.f)));
            work.jobs[bin].push_back({i, j});
        }
        if (agl > 415 || norm2(page.delta) > (radius + 430) * (radius + 430))
            continue;
        for (int j = 0; j < int(net.props.size()); ++j) {
            auto& prop = net.props[j];
            auto d = page.relative(prop.pose.center);
            auto kind = prop.look.kind;
            float reach = kind >= ManhattanHydrant ? 98
                          : kind == Posts          ? 111
                          : kind < Mast            ? 322
                          : kind >= Stop           ? 268
                                                   : 412;
            float dist = norm2(d) + agl * agl;
            if (dist > reach * reach || !view.visible(d, 12))
                continue;
            work.jobs[unsigned(std::sqrt(dist) / 168)].push_back({i, ~j});
        }
    }
    for (auto& group : work.jobs)
        for (auto job : group) {
            if (view.full())
                return;
            const auto& page = pages[job.slot];
            if (job.index >= 0)
                view.drive(page, page.net->blocks[job.index]);
            else
                view.fixture(page, page.net->props[~job.index]);
        }
}
} // namespace frog
