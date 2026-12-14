#include "street_furniture.hpp"
#include "mesh_builder.hpp"
#include "vector_tile.hpp"
#include "city_landmarks.hpp"
#include <algorithm>

namespace frog::street {
namespace {
using namespace architecture;
constexpr Vec3 east{1, 0, 0}, front{0, 0, -1};
constexpr Paint black{0x202023, steel}, voidBlack{0x0d1013}, charcoal{0x3b3c3a, steel}, aged{0x928f80, steel},
    gold{0xc39b58, steel}, paper{0xe3dfce}, enamel{0x1ffffff, steel};

// Material 26 already draws the traffic contact layer. The car layout
// occupies the low two bytes. Bit 16 selects a small circular contact.
void pad(Builder& b, double radius, double x = 0., double z = 0.) {
    auto& mesh = b.meshes.back();
    uint32_t i = uint32_t(mesh.vertices.size());
    for (auto uv : std::array<Point, 4>{{{-1, -1}, {-1, 1}, {1, 1}, {1, -1}}})
        b.vertex({x + uv.x * radius, .013, z + uv.z * radius}, up, uv.x, uv.z,
                 {0x10000u, static_cast<Finish>(26)});
    mesh.indices.insert(mesh.indices.end(), {i, i + 1, i + 2, i, i + 2, i + 3});
}

// Rings describe a turned casting. Each colour belongs to the surface
// between this ring and the previous one. Positive Z is along the kerb
// on post arrays. Single objects face the carriageway or pavement.
struct Course {
    double y, radius;
    Paint finish{};
};
void casting(Builder& b, int sides, std::initializer_list<Course> shape, Vec3 shift = {}) {
    for (int i = 0; i < sides; ++i) {
        auto a = ring(i * 2 * pi / sides), c = ring((i + 1) * 2 * pi / sides);
        auto first = shape.begin();
        Vec3 left = shift + up * first->y + a * first->radius,
             right = shift + up * first->y + c * first->radius;
        for (auto j = first + 1; j != shape.end(); ++j) {
            Vec3 center = shift + up * j->y;
            Vec3 u = center + a * j->radius, v = center + c * j->radius;
            double h = j->y - j[-1].y, dr = j->radius - j[-1].radius;
            if (j->radius <= 0) {
                b.triangle(left, right, center, j->finish);
            } else if (j->finish.finish == steel && h > 0 && dr < h) {
                // Painted metal uses the existing clear-coat normal
                // encoding, interpolating along the cylindrical section.
                Paint coat{j->finish.rgb, static_cast<Finish>(27)};
                Vec3 n = unit(a * h - up * dr), m = unit(c * h - up * dr);
                auto& mesh = b.meshes.back();
                uint32_t k = uint32_t(mesh.vertices.size());
                b.vertex(left, n, 0, 0, coat);
                b.vertex(right, m, 1, 0, coat);
                b.vertex(v, m, 1, 1, coat);
                b.vertex(u, n, 0, 1, coat);
                mesh.indices.insert(mesh.indices.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
            } else {
                b.quad(left, right, v, u, j->finish);
            }
            left = u;
            right = v;
        }
    }
}

void hydrant(Builder& b) {
    pad(b, .39);
    // Narrow fluted barrel, bright bonnet, two chain caps and a larger
    // street-facing outlet. Raised ribs catch light along the dark shaft.
    casting(b, 12,
            {{-.08, .151},
             {.049, .151, black},
             {.065, .137, charcoal},
             {.095, .137, black},
             {.116, .12, charcoal},
             {.544, .12, black},
             {.558, .144, charcoal},
             {.591, .144, black},
             {.602, .171, aged},
             {.626, .171, zinc},
             {.639, .155, aged},
             {.676, .142, zinc},
             {.727, .113, zinc},
             {.759, .065, zinc},
             {.76, 0, aged}});
    for (int i = 0; i < 12; i++) {
        auto d = ring(i * pi / 6);
        b.tube(d * .118 + up * .115, d * .118 + up * .34, .009, charcoal, 5);
        b.tube(d * .145 + up * .647, d * .068 + up * .761, .007, aged, 5);
    }
    b.tube(up * .76, up * .794, .061, zinc, 12, true);
    b.tube(up * .782, up * .843, .036, charcoal, 5, true);
    for (auto d : {front, east, east * (-1)}) {
        double r = d.x == 0 ? .084 : .068;
        auto at = [&](double t) { return up * .446 + d * t; };
        b.tube(at(.08), at(.168), r, black, 8);
        b.tube(at(.166), at(.193), r + .012, charcoal, 8, true);
        b.tube(at(.192), at(.208), r, black, 8, true);
        b.tube(at(.205), at(.234), .028, charcoal, 5, true);
        if (d.x != 0) {
            Vec3 u = at(.188) - up * r, v = at(.196) - up * .242, w = at(.128) - up * .281;
            b.tube(u, v, .0075, aged, 5);
            b.tube(v, w, .0075, aged, 5);
        }
    }
}

void litterBasket(Builder& b) {
    pad(b, .468);
    // The dark liner sits behind a splayed steel basket. Short offset
    // segments give the lattice a diamond silhouette without a texture.
    constexpr Paint wire{0x395244, steel}, liner{0x292a2a}, rim{0x476453, steel};
    casting(b, 12,
            {{-.056, .218},
             {.052, .218, wire},
             {.053, .201, wire},
             {.722, .262, liner},
             {.778, .277, wire},
             {.806, .286, rim},
             {.821, .271, rim},
             {.809, .244, wire},
             {.716, .234, voidBlack},
             {.697, 0, voidBlack}});
    auto edge = [](double i, int j) { return ring(i * pi / 6, .21 + j * .0159) + up * (.067 + j * .167); };
    for (int i = 0; i < 12; i++) {
        for (int j = 0; j < 4; j++) {
            for (int sign : {-1, 1}) {
                Vec3 a = edge(i + (j % 2) * .5, j), z = edge(i + (j % 2) * .5 + .5 * sign, j + 1);
                Vec3 u = up * .009;
                if (sign < 0)
                    u = u * (-1);
                b.quad(a - u, z - u, z + u, a + u, wire);
            }
        }
        if (i % 3 == 0)
            b.tube(edge(i, 0), edge(i, 4), .012, rim, 5);
    }
    for (int j : {0, 2, 4})
        b.tube(up * (.058 + j * .167), up * (.085 + j * .167), .219 + j * .016, rim, 12);
    b.tube(up * .768, up * .80, .289, wire, 12);
    for (int k : {-1, 1}) {
        b.box({0, .517, .26 * k}, .205, .116, .014, wire);
        b.panel({0, .537, .269 * k}, east * (.064 * k), up * .006, paper);
        b.panel({0, .508, .269 * k}, east * (.047 * k), up * .005, paper);
    }
}

void pillar(Builder& b) {
    pad(b, .481);
    // Black shoe, iron door, projecting rain hood, rolled crown and
    // raised brass latch. The timetable is suggested only at close range.
    constexpr Paint wine{0x701419, steel}, rim{0x9c1920, steel};
    casting(b, 16,
            {{-.08, .25},
             {.041, .25, black},
             {.06, .238, charcoal},
             {.31, .238, black},
             {.321, .239, charcoal},
             {.327, .23, wine},
             {1.248, .23, enamel},
             {1.26, .25, rim},
             {1.289, .25, wine},
             {1.303, .277, rim},
             {1.326, .277, enamel},
             {1.335, .31, wine},
             {1.39, .31, enamel},
             {1.403, .294, rim},
             {1.429, .213, enamel},
             {1.439, .092, enamel},
             {1.436, 0, rim}});
    for (int side : {1, -1}) {
        b.box({side * .162, .783, -.164}, .009, .912, .013, wine);
        for (double y : {.44, .91})
            b.tube({side * .167, y, -.165}, {side * .167, y + .085, -.165}, .012, rim, 7, true);
    }
    b.box({0, 1.114, -.197}, .314, .154, .074, rim);
    b.box({0, 1.122, -.238}, .281, .073, .018, voidBlack);
    b.box({0, 1.169, -.247}, .328, .024, .089, enamel);
    b.box({0, 1.074, -.225}, .302, .014, .055, enamel);
    b.box({0, .902, -.223}, .15, .222, .027, wine);
    b.panel({0, .902, -.237}, east * (-.064), up * .098, paper);
    for (int i = 0; i < 10; i++) {
        double span = i % 4 == 0 ? .038 : .052;
        b.panel({span - .052, .983 - i * .017, -.238}, east * (-span), up * (i ? .0018 : .005),
                i ? charcoal : rim);
    }
    b.tube({.124, .71, -.186}, {.124, .71, -.216}, .019, gold, 8, true);
    b.tube({.124, .71, -.214}, {.124, .71, -.22}, .009, black, 6, true);
    for (double y : {.524, .56}) {
        b.box({0, y, -.229}, .071, .004, .008, rim);
        b.box({0, y + .02, -.229}, .006, .041, .007, rim);
    }
}

void westminster(Builder& b) {
    pad(b, .536);
    constexpr Paint body{0x222625, steel}, ribs{0x343636, steel};
    casting(b, 16,
            {{-.061, .296},
             {.041, .296, ribs},
             {.059, .281, black},
             {.127, .281, body},
             {.145, .275, gold},
             {.682, .275, body},
             {.704, .29, gold},
             {.731, .29, ribs},
             {.74, .208, body},
             {.904, .208, voidBlack},
             {.935, .306, body},
             {.958, .306, ribs},
             {.981, .258, body},
             {1.00, .14, body},
             {1.007, 0, ribs}});
    for (int i = 0; i < 16; i++) {
        auto d = ring(i * pi / 8);
        b.tube(d * .274 + up * .136, d * .274 + up * .682, .009, ribs, 5);
        if (i % 4 == 0)
            b.box(d * .235 + up * .821, .079, .206, .079, body);
    }
}

void parisBasket(Builder& b) {
    pad(b, .289, .166);
    // Hooped bag holders have a broad foot and an enamelled stem.
    // The folded liner uses irregular facets to break up highlights.
    constexpr Paint dark{0x375439, steel}, leaf{0x639645, steel}, film{0xb5b7a6}, shade{0x98a194};
    b.tube({.166, -.085, 0}, {.166, .031, 0}, .141, dark, 12, true);
    b.box({.198, .471, 0}, .067, .893, .06, enamel);
    b.box({.129, .916, 0}, .205, .063, .06, dark);
    casting(b, 12,
            {{.778, .182},
             {.79, .203, leaf},
             {.831, .203, enamel},
             {.842, .212, leaf},
             {.875, .212, enamel},
             {.883, .181, leaf},
             {.781, .168, shade},
             {.732, 0, charcoal}},
            {-.045, 0, 0});
    auto fold = [](int i, int row) {
        constexpr double radii[]{.066, .134, .139, .166, .179, .184, .199};
        constexpr double y[]{.181, .228, .294, .411, .563, .748, .804};
        i %= 24;
        double crease = (i % 4 == 1 ? -.012 : .003) + ((3 * i + row * 4) % 7 - 3) * .002;
        return Vec3{-.051 + .018 * std::sin(row), y[row] + crease, 0} +
               ring(i * pi / 12 + (row % 2) * .035, radii[row] + crease);
    };
    for (int i = 0; i < 24; ++i) {
        for (int k = 0; k < 6; ++k) {
            auto a = fold(i, k), c = fold(i + 1, k), d = fold(i + 1, k + 1), e = fold(i, k + 1);
            auto filmColor = k == 5 ? Paint{0x89a97b} : k < 2 ? Paint{0x838780} : i % 3 ? film : shade;
            b.triangle(a, c, d, filmColor);
            b.triangle(a, d, e, (i + k) % 5 ? filmColor : shade);
        }
        b.triangle(fold(i + 1, 0), fold(i, 0), {-.05, .182, 0}, shade);
    }
}

void parisPosts(Builder& b) {
    for (int i : {-1, 0, 1}) {
        pad(b, .173, 0, i * 1.55);
        auto band = i == 1 ? paper : charcoal;
        casting(b, 8,
                {{-.102, .053},
                 {.073, .053, black},
                 {.087, .041, charcoal},
                 {.802, .041, enamel},
                 {.821, .052, black},
                 {.84, .052, charcoal},
                 {.856, .036, black},
                 {.891, .056, band},
                 {.93, .05, band},
                 {.954, .025, band},
                 {.964, 0, band}},
                {0, 0, i * 1.55});
    }
}

void tokyoGuard(Builder& b) {
    // Paired arched rails and a doubled lower loop. Keep the mesh
    // slender enough to read the street and feet behind the rail.
    constexpr Paint forest{0x24453d, steel}, mint{0x39655a, steel}, lime{0xb8c351};
    for (double z : {-1.74, 0., 1.74}) {
        pad(b, .19, 0, z);
        b.tube({0, -.136, z}, {0, .836, z}, .047, enamel, 8, true);
        b.tube({0, .781, z}, {0, .822, z}, .048, forest, 8);
        b.tube({0, .012, z}, {0, .081, z}, .058, forest, 8, true);
        if (z != 0.)
            b.tube({0, .672, z}, {0, .716, z}, .048, lime, 8);
    }
    for (double y : {.187, .43})
        b.tube({0, y, -1.74}, {0, y, 1.74}, .03, enamel, 7);
    for (int sign : {-1, 1}) {
        Vec3 prev{0, .43, sign * .159};
        for (int i = 0; i <= 8; i++) {
            double a = pi * i / 8;
            Vec3 pos{0, .432 + .377 * std::sin(a), sign * (.87 - .704 * std::cos(a))};
            if (i)
                b.tube(prev, pos, .025, mint, 6);
            prev = pos;
        }
        Vec3 hinge{0, .187, sign * .415};
        b.tube(hinge, {0, .431, sign * .75}, .022, forest, 6);
        b.tube({0, .187, sign * 1.325}, {0, .431, sign * .99}, .022, forest, 6);
    }
    b.box({-.002, .608, 0}, .105, .174, .102, forest);
    b.box({-.002, .624, 0}, .109, .086, .08, paper);
}

struct Model {
    std::string_view name;
    void (*generate)(Builder&);
    Dimensions size;
};
constexpr Model furniture[] = {
    {"New York fire hydrant", hydrant, {.47f, .47f, 930}},
    {"New York litter basket", litterBasket, {.58f, .58f, 570}},
    {"London pillar box", pillar, {.62f, .62f, 800}},
    {"Westminster litter bin", westminster, {.62f, .62f, 650}},
    {"Paris bag holder", parisBasket, {.43f, .62f, 550}},
    {"Paris bollards", parisPosts, {3.22f, .12f, 470}},
    {"Tokyo roadside guard", tokyoGuard, {3.6f, .12f, 550}},
};
static_assert(std::size(furniture) == End - ManhattanHydrant);
} // namespace
void appendFurniture(Builder& b) {
    for (auto& model : furniture) {
        b.name = model.name;
        b.start();
        model.generate(b);
    }
}
Dimensions furnitureSize(Kind kind) {
    return furniture[kind - ManhattanHydrant].size;
}

namespace {
// Check a proposal against the same finite centre lines as the ground
// shader. The coarse road mask also covers valid kerb positions, so it
// cannot by itself keep a guard rail off a second carriageway.
bool onWalk(const VectorTile& tile, Point p, float margin) {
    float unit = float(512. / tile.span);
    float x = p.x * unit + 256.f, z = p.z * unit + 256.f;
    if (x < 1 || z < 1 || x >= 511 || z >= 511)
        return false;
    size_t i = int(z) * 512 + int(x);
    if ((tile.surface[i] >> 21) || tile.ground[i * 4 + 1] > 24 || tile.ground[i * 4 + 2] > 120)
        return false;
    auto decode = [&](uint32_t end) {
        return Point{(float(end & 65535) - 24576) / (64 * unit), (float(end >> 16) - 24576) / (64 * unit)};
    };
    unsigned start = int(z - .5f) * 512 + int(x - .5f);
    bool found = false;
    for (unsigned j : {0u, 1u, 512u, 513u}) {
        unsigned id = tile.surface[start + j] & 65535u;
        if (!id)
            continue;
        const auto& line = tile.streets[id - 1];
        float width = float(line.traits & 4095) * .005f;
        if (width < 1.35f)
            continue;
        Point a = decode(line.a), b = decode(line.b);
        float dx = b.x - a.x, dz = b.z - a.z;
        float u = p.x - a.x, v = p.z - a.z;
        float t = std::clamp((u * dx + v * dz) / std::max(1.e-8f, dx * dx + dz * dz), 0.f, 1.f);
        u -= t * dx;
        v -= t * dz;
        float edge = std::sqrt(u * u + v * v) - width;
        if (edge < margin)
            return false;
        if (edge < .72f && width >= 3.7f && !(line.traits & 0xe000u) &&
            (tile.streetPaint.empty() || !(tile.streetPaint[(id - 1) * 4 + 3] & 2048u)))
            found = true;
    }
    return found;
}
} // namespace

void installFurniture(std::vector<Prop>& placed, std::span<const Prop> proposals, const VectorTile& tile) {
    if (proposals.empty())
        return;
    // One bounded spatial join per cached road network. The original
    // signal, light and parking layout always keeps priority.
    struct Obstacle {
        Point center;
        float radius;
        unsigned previous;
    };
    std::array<unsigned, 64 * 64> heads{};
    std::vector<Obstacle> obstacles;
    auto bin = [&](float d) { return std::clamp(int(d * float(64. / tile.span) + 32), 0, 63); };
    auto insert = [&](Point p, float radius) {
        auto& head = heads[bin(p.z) * 64 + bin(p.x)];
        obstacles.push_back({p, radius, head});
        head = unsigned(obstacles.size());
    };
    for (auto& prop : placed) {
        auto type = prop.look.kind;
        insert(prop.pose.center, type == Posts ? 1.4f : type < Mast ? -1.f : .44f);
    }
    for (auto& t : tile.trees)
        insert(t.center, 1.12f);
    // Respect custom building replacements, some of which are larger
    // than the low-detail footprint on the vector page.
    struct Lot {
        Point center, axis;
        float halfX, halfZ;
    };
    std::vector<Lot> landmarks;
    for (const auto& building : cityLandmarks()) {
        if (building.crossing)
            continue;
        Point center{float(std::remainder(building.at.lon - tile.origin.lon, 360.) * rad * radius *
                           std::cos(tile.origin.lat * rad)),
                     float((tile.origin.lat - building.at.lat) * rad * radius)};
        if (std::max(std::abs(center.x), std::abs(center.z)) >
            tile.span * .51 + building.east + building.south + 2)
            continue;
        landmarks.push_back({center,
                             {float(std::cos(building.angle * rad)), float(std::sin(building.angle * rad))},
                             float(building.east),
                             float(building.south)});
    }
    std::vector<Point> pillars;
    unsigned budget = 524288;
    for (auto& site : proposals) {
        if (placed.size() >= 24000)
            break;
        auto [p, d] = site.pose;
        auto kind = site.look.kind;
        auto size = furnitureSize(kind);
        float margin = .5f * size.length + .17f;
        bool free = onWalk(tile, p, .5f * size.width + .09f);
        for (const auto& lot : landmarks) {
            float x = p.x - lot.center.x, z = p.z - lot.center.z;
            if (std::abs(x * lot.axis.x + z * lot.axis.z) < lot.halfX + margin &&
                std::abs(z * lot.axis.x - x * lot.axis.z) < lot.halfZ + margin)
                free = false;
        }
        // A single post box can serve both sides of the same block.
        if (kind == PillarBox)
            for (auto other : pillars) {
                if (!--budget)
                    return;
                float x = p.x - other.x, z = p.z - other.z;
                if (x * x + z * z < 115 * 115) {
                    free = false;
                    break;
                }
            }
        if (free && size.length > 1.f) {
            for (float side : {-.48f, .48f}) {
                float u = side * size.length;
                free &= onWalk(tile, {p.x + d.x * u, p.z + d.z * u}, .16f);
            }
        }
        if (!free)
            continue;
        for (int z = bin(p.z - 6); free && z <= bin(p.z + 6); ++z) {
            for (int x = bin(p.x - 6); free && x <= bin(p.x + 6); ++x) {
                for (auto id = heads[z * 64 + x]; id;) {
                    if (!--budget)
                        return;
                    const auto& obstacle = obstacles[id - 1];
                    id = obstacle.previous;
                    if (obstacle.radius < 0 && kind != ManhattanHydrant)
                        continue;
                    float range = obstacle.radius < 0 ? 5.8f : obstacle.radius + margin;
                    float a = p.x - obstacle.center.x, b = p.z - obstacle.center.z;
                    if (a * a + b * b < range * range) {
                        free = false;
                        break;
                    }
                }
            }
        }
        if (free) {
            if (kind == PillarBox)
                pillars.push_back(p);
            placed.push_back(site);
            insert(p, margin);
        }
    }
}
} // namespace frog::street
