#include "traffic.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <set>
#include <utility>

namespace frog {
namespace {
struct Surface {
    uint32_t color, material;
};
constexpr Surface enamel{0x1ffffff, 2}, glass{0x314653, 1}, trim{0x24252a, 0}, rubber{0x18181b, 0},
    alloy{0xb1b2b4, 2}, headlamp{0xffefcd, 5}, tail{0xda2417, 6}, plate{0xece9df, 0};

enum Model : uint32_t { Sedan, Compact, Crossover, Utility, Cargo, Pickup, Sport, Shuttle, Count };
struct Shape {
    double length, width, height, tyre, axle, belt;
    // Setbacks from the bumpers to the glazing's lower and upper edges.
    double hood, windscreen, trunk, rearGlass;
};
constexpr Shape shapes[Count]{{4.74, 1.86, 1.48, .332, 2.79, .93, 1.34, .76, .85, .62},
                              {4.09, 1.76, 1.49, .307, 2.52, .92, 1.10, .75, .14, .40},
                              {4.59, 1.89, 1.69, .356, 2.76, 1.04, 1.25, .76, .26, .55},
                              {5.12, 2.02, 1.89, .389, 3.02, 1.14, 1.43, .66, .13, .25},
                              {5.73, 2.02, 2.49, .372, 3.49, 1.15, .89, .68, .042, .038},
                              {5.68, 2.01, 1.88, .388, 3.61, 1.19, 1.58, .63, 1.95, .11},
                              {4.51, 1.91, 1.33, .338, 2.72, .80, 1.44, .76, .77, .68},
                              {8.35, 2.32, 3.08, .47, 4.79, 1.20, .08, .30, .065, .05}};
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

struct ModelBuilder {
    Landmark mesh;
    using Rim = std::array<Vec3, 8>;
    static Rim rim(double radius, double y, double nose, double tailZ, double bevel) {
        double a = radius - bevel, b = nose + bevel, c = tailZ - bevel;
        return {{{-a, y, nose},
                 {-radius, y, b},
                 {-radius, y, c},
                 {-a, y, tailZ},
                 {a, y, tailZ},
                 {radius, y, c},
                 {radius, y, b},
                 {a, y, nose}}};
    }
    void quad(Vec3 a, Vec3 b, Vec3 c, Vec3 d, Surface surface) {
        Vec3 n = unit(cross(b - a, d - a));
        auto k = uint32_t(mesh.vertices.size());
        for (Vec3 v : {a, b, c, d})
            mesh.vertices.push_back({float(v.x), float(v.y), float(v.z), float(n.x), float(n.y), float(n.z),
                                     float(v.x + v.z), float(v.y), surface.color, surface.material});
        mesh.indices.insert(mesh.indices.end(), {k, k + 1, k + 2, k, k + 2, k + 3});
    }
    void plateAt(Vec3 p, Vec3 halfA, Vec3 halfB, Surface mat) {
        quad(p - halfA - halfB, p + halfA - halfB, p + halfA + halfB, p - halfA + halfB, mat);
    }
    void roofBox(Vec3 p, double width, double height, double depth, Surface mat) {
        Vec3 u{width * .5, 0, 0}, v{0, height * .5, 0}, w{0, 0, depth * .5};
        p = p + v;
        plateAt(p + v, w, u, mat);
        for (double side : {-1., 1.}) {
            plateAt(p + u * side, v, w * side, mat);
            plateAt(p + w * side, u * side, v, mat);
        }
    }
    void band(const Rim& low, const Rim& high, Surface mat, Surface bevel) {
        for (unsigned i = 0; i < 8; i++) {
            unsigned j = (i + 1) % 8;
            quad(low[i], low[j], high[j], high[i], i % 2 ? mat : bevel);
        }
    }
    void lid(const Rim& shape, Surface mat, bool underside = false) {
        for (unsigned i = 0; i < 3; i++) {
            auto a = shape[i], b = shape[i + 1], c = shape[6 - i], d = shape[7 - i];
            if (underside)
                quad(a, d, c, b, mat);
            else
                quad(a, b, c, d, mat);
        }
    }
    void wheel(double side, double z, const Shape& car) {
        const double r = car.tyre;
        const double x = side * (car.width * .5 + .016);
        auto circle = [&](int i, double scale, double depth) {
            auto angle = i * side * (30 * rad);
            return Vec3{x + side * depth, r + std::cos(angle) * scale * r, z + std::sin(angle) * scale * r};
        };
        // A black sidewall, a recessed alloy rim with six spokes,
        // tyre tread, and the dark hub behind the spokes.
        for (int i = 0; i < 12; i++) {
            auto a = circle(i, 1, 0), b = circle(i + 1, 1, 0), c = circle(i + 1, .64, 0),
                 d = circle(i, .64, 0);
            quad(a, b, c, d, rubber);
            quad(b, a, circle(i, 1, -.218), circle(i + 1, 1, -.218), rubber);
            quad(d, c, circle(i + 1, .21, .012), circle(i, .21, .012), i % 2 ? alloy : trim);
        }
        plateAt({x + side * .014, r, z}, {0, .214 * r, 0}, {0, 0, .214 * r * side}, alloy);
        plateAt({x - side * .20, r, z}, {0, .76 * r, 0}, {0, 0, -.76 * r * side}, rubber);
    }
    void build(Model model) {
        Shape s = shapes[model];
        double half = s.width * .5, front = -s.length * .5, back = -front;
        const double belly = s.tyre * .75, sill = belly + .106, belt = s.belt;
        const bool tall = model == Cargo || model == Shuttle;
        auto bottom = rim(half - .068, belly, front + .07, back - .07, .145);
        auto rocker = rim(half, sill, front, back, .139);
        auto shoulder = rim(half, belt - .10, front, back, .139);
        auto top = rim(half - .05, belt, front + .074, back - .074, .141);
        lid(bottom, trim, true);
        band(bottom, rocker, trim, trim);
        band(rocker, shoulder, enamel, enamel);
        band(shoulder, top, enamel, enamel);
        lid(top, enamel);
        double start = front + s.hood, finish = back - s.trunk;
        double bottomGlass = belt + .016;
        double cornice = s.height - .09;
        double rail = half - .046;
        double roofWidth = rail - (tall ? .08 : .147);
        auto seal = rim(rail, belt - .012, start, finish, .083);
        auto low = rim(rail, bottomGlass, start, finish, .083);
        auto high = rim(roofWidth, cornice, start + s.windscreen, finish - s.rearGlass, .112);
        auto roof =
            rim(roofWidth - .07, s.height, start + s.windscreen + .113, finish - s.rearGlass - .1, .153);
        band(seal, low, trim, trim);
        band(low, high, glass, enamel);
        band(high, roof, enamel, enamel);
        lid(roof, enamel);
        // Roof silhouettes carry most of the visual difference from above.
        double z0 = roof[0].z, z1 = roof[3].z, middle = (z0 + z1) * .5;
        if (model == Sport || model == Crossover) {
            plateAt({0, s.height + .006, middle}, {roofWidth - .206, 0, 0}, {0, 0, -(z1 - z0) * .42}, glass);
            if (model == Crossover)
                plateAt({0, s.height + .012, middle}, {roofWidth - .20, 0, 0}, {0, 0, -.043}, trim);
        }
        if (model == Crossover || model == Utility) {
            for (double side : {-1., 1.})
                roofBox({side * (roofWidth - .124), s.height, middle}, .061, .074, (z1 - z0) * .84, trim);
        }
        if (model == Cargo) {
            for (int i = -2; i <= 2; i++)
                roofBox({.285 * i, s.height, middle + .18}, .065, .034, (z1 - z0) * .81, enamel);
            quad({-.025, bottomGlass, finish + .005}, {.025, bottomGlass, finish + .005},
                 {.025, cornice, finish - s.rearGlass + .005}, {-.025, cornice, finish - s.rearGlass + .005},
                 trim);
        }

        for (double side : {-1., 1.}) {
            wheel(side, s.axle * .5, s);
            wheel(side, -s.axle * .5, s);
            // Infill follows the tapered side glazing at each end.
            auto panel = [&](double left, double right, Surface mat) {
                auto point = [&](double t, bool upper) {
                    double x = (upper ? roofWidth : rail) + .004;
                    double a = upper ? start + s.windscreen + .112 : start + .083;
                    double b = upper ? finish - s.rearGlass - .112 : finish - .083;
                    return Vec3{x * side, upper ? cornice : bottomGlass, std::lerp(a, b, t)};
                };
                if (side < 0)
                    std::swap(left, right);
                quad(point(left, false), point(left, true), point(right, true), point(right, false), mat);
            };
            panel(.0, .025, trim);
            panel(.965, 1., enamel);
            if (model == Cargo)
                panel(.285, 1., enamel);
            else if (model == Shuttle)
                for (int i = 1; i <= 7; i++)
                    panel(i * .125 - .012, i * .125 + .012, trim);
            else {
                panel(.44, .49, trim);
                if (model == Utility || model == Crossover)
                    panel(.75, .79, enamel);
            }
            // Highlight and shadow strips along the side, mirrors, door pulls.
            Vec3 longEdge{0, 0, -side * (back - .19)};
            plateAt({side * (half + .004), sill + .03, 0}, longEdge, {0, .032, 0}, trim);
            plateAt({side * (half + .003), belt - .15, 0}, longEdge, {0, .015, 0},
                    model == Shuttle ? trim : alloy);
            for (int i = 0; i < (tall || model == Sport ? 1 : 2); i++)
                plateAt({side * (half + .009), belt - .22, std::lerp(start, finish, .388 + i * .41)},
                        {0, 0, -side * .088}, {0, .019, 0}, alloy);
            double x = side * (half + .048), y = belt + .105;
            plateAt({x, y, start + .25}, {.095, 0, 0}, {0, -.059, 0}, trim);
            plateAt({x, y, start + .27}, {.095, 0, 0}, {0, .059, 0}, alloy);
            plateAt({x, y + .06, start + .26}, {.095, 0, 0}, {0, 0, -.067}, enamel);

            for (double end : {-1., 1.}) {
                double z = back * end;
                double lampHeight = belt - .20;
                plateAt({side * (half - .296), lampHeight, z + .008 * end}, {end * .152, 0, 0}, {0, .062, 0},
                        end > 0 ? tail : headlamp);
                plateAt({side * (half + .003), lampHeight, z - .17 * end}, {0, 0, -side * .067}, {0, .052, 0},
                        end > 0 ? tail : headlamp);
            }
        }
        // Grille and rear license plate on the vertical end faces.
        plateAt({0, belt - .263, front - .004}, {-.46, 0, 0}, {0, .10, 0}, trim);
        plateAt({0, belt - .234, front - .008}, {-.422, 0, 0}, {0, .016, 0}, alloy);
        plateAt({0, belt - .281, back + .008}, {.17, 0, 0}, {0, .08, 0}, plate);
        if (model == Pickup) {
            double bed = (finish + back) * .5;
            plateAt({0, belt + .009, bed}, {half - .15, 0, 0}, {0, 0, -s.trunk * .44}, trim);
            for (double side : {-1., 1.})
                roofBox({side * (half - .129), belt, bed}, .115, .092, s.trunk - .198, enamel);
            roofBox({0, belt, back - .137}, 2 * half - .36, .092, .106, enamel);
        }
        if (model == Shuttle)
            for (double z : {-1.5, 1.5}) {
                roofBox({0, s.height, z}, 1.34, .163, 1.36, alloy);
                for (int i = -3; i <= 3; i++)
                    plateAt({0, s.height + .169, z + .129 * i}, {.46, 0, 0}, {0, 0, -.026}, trim);
            }
    }
};

uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
double fraction(uint32_t seed) {
    return double(mix(seed)) / 4294967296.;
}
} // namespace

std::vector<Landmark> vehicles() {
    std::vector<Landmark> result;
    result.reserve(Count);
    for (uint32_t i = 0; i < Count; i++) {
        ModelBuilder b;
        b.build(Model(i));
        result.emplace_back(std::move(b.mesh));
    }
    return result;
}

Traffic::Traffic(const std::vector<Landmark>& meshes) {
    // Link panel endpoints rather than relying on mesh upload order. A deck
    // can be split into any number of visibility groups.
    auto key = [](Vec3 v) { return std::pair{int(std::round(v.x * 100)), int(std::round(v.z * 100))}; };
    using Key = decltype(key({}));
    std::map<Key, const DeckPanel*> panels;
    std::set<Key> ends;
    for (auto& mesh : meshes)
        for (auto& face : mesh.panels) {
            panels.emplace(key((face.a + face.b) * .5), &face);
            ends.emplace(key((face.c + face.d) * .5));
        }
    for (auto [first, panel] : panels) {
        if (ends.contains(first))
            continue;
        const bool gate = panel->direction == 0;
        const int n = panel->lanes;
        for (int i = 0; i < n; i++) {
            auto center = [=](Vec3 a, Vec3 b) {
                // Each deck has a 45 cm painted shoulder. Give the outer
                // lanes extra clearance at the western span's steelwork.
                double w = length(b - a);
                double bias = gate ? 0 : std::clamp((22. - w) * .30, 0., .54);
                double half = .5 * (w - .90) - bias * 1.25;
                return (a + b) * .5 + (b - a) * ((2. * (i + .5) / n - 1) * half / w);
            };
            bool reverse = gate ? i < n / 2 : panel->direction < 0;
            int index = gate ? (reverse ? n / 2 - 1 - i : i - n / 2) : (reverse ? n - 1 - i : i);
            Lane lane;
            lane.seed =
                mix(uint32_t(first.first) * 17u ^ uint32_t(first.second) * 397u ^ uint32_t(i) * 8377u);
            lane.speed = (gate ? 21.3 : 24.7) - index * 1.35 + fraction(lane.seed) * .75;
            lane.spacing = (gate ? 69. : 81.) + index * 3. + fraction(lane.seed + 1) * 14.;
            lane.road.push_back({center(panel->a, panel->b), 0});
            auto section = panel;
            for (size_t j = 0; j < panels.size(); j++) {
                lane.road.push_back({center(section->d, section->c), 0});
                auto next = panels.find(key((section->c + section->d) * .5));
                if (next == panels.end())
                    break;
                section = next->second;
            }
            if (reverse)
                std::reverse(lane.road.begin(), lane.road.end());
            for (size_t j = 1; j < lane.road.size(); j++) {
                auto& before = lane.road[j - 1];
                auto& current = lane.road[j];
                current.distance = before.distance + length(current.point - before.point);
            }
            lanes.push_back(std::move(lane));
        }
    }
    // A closed circuit along the one-way First and Fremont approaches.
    // Ground traffic passes under the two ends of Salesforce Transit Center.
    constexpr Vec3 turns[] = {
        {3111.65, 0, 355.65}, {3385.15, 0, 632.65}, {3461, 0, 557.2}, {3186.6, 0, 280.7}};
    constexpr double turnSpeed = 4.7;
    auto& path = downtown.road;
    auto append = [&](Vec3 p, double speed) {
        auto& prev = path.back();
        auto segment = length(p - prev.point);
        path.push_back({p, prev.distance + segment, prev.time + 2. * segment / (speed + prev.speed), speed});
    };
    auto straight = [&](Vec3 stop) {
        Vec3 start = path.back().point;
        auto span = length(stop - start);
        int count = int(std::ceil(span / 5.));
        for (int j = 1; j <= count; j++) {
            double t = double(j) / count;
            double toBend = std::min(t, 1. - t) * span;
            // The speed limit is reached after about 29 metres. A common
            // velocity profile at a given station keeps every car in order.
            double speed = std::min(10.4, std::sqrt(turnSpeed * turnSpeed + 2. * 1.5 * toBend));
            append(start + (stop - start) * t, speed);
        }
    };
    constexpr int corners = std::size(turns);
    for (int i = 0; i < corners; i++) {
        Vec3 corner = turns[i];
        Vec3 a = unit(turns[(i + corners - 1) % corners] - corner) * 12;
        Vec3 b = unit(turns[(i + 1) % corners] - corner) * 12;
        if (path.empty())
            path.push_back({corner + a, 0, 0, turnSpeed});
        else
            straight(corner + a);
        for (int j = 1; j <= 24; j++) {
            double t = j / 24.;
            append(corner + a * ((1. - t) * (1. - t)) + b * (t * t), turnSpeed);
        }
    }
    straight(path.front().point);
}

Vec3 Traffic::Lane::at(double distance) const {
    auto b = std::lower_bound(road.begin() + 1, road.end() - 1, distance,
                              [](auto& s, double target) { return s.distance < target; });
    auto a = b - 1;
    double t = (distance - a->distance) / (b->distance - a->distance);
    auto p = a->point + (b->point - a->point) * t;
    // At every charted landing the DEM already intersects the asphalt.
    // Continue below the abutment until the entire vehicle is occluded.
    double beyond = std::max(-distance, distance - road.back().distance);
    if (beyond > 0)
        p.y -= beyond * .15 * smooth(0., 18., beyond);
    return p;
}

void Traffic::sample(double seconds, Terrain terrain, std::vector<Vehicle>& out) const {
    constexpr uint32_t paints[]{0xedece7, 0xe9e8e1, 0x1e2026, 0x353739, 0x929a9f, 0xc3c7c9,
                                0xe9edf3, 0x363f48, 0x263b5e, 0x7e2732, 0xeeeae1, 0x20242b,
                                0x63676b, 0xa6382a, 0x54696c, 0x354752, 0xcccac3, 0xdbdcd4,
                                0xc1b39f, 0x272527, 0xadbfcb, 0x284635, 0xd49235, 0x345f9b};
    constexpr Model types[]{Sedan,     Sedan,   Compact,   Crossover, Utility,   Pickup,  Compact,   Sport,
                            Crossover, Sedan,   Cargo,     Utility,   Crossover, Sedan,   Sedan,     Pickup,
                            Utility,   Compact, Crossover, Sedan,     Crossover, Shuttle, Cargo,     Sport,
                            Crossover, Sedan,   Utility,   Compact,   Pickup,    Sedan,   Crossover, Sedan};
    out.clear();
    if (!std::isfinite(seconds))
        return;
    if (out.capacity() < 1024)
        out.reserve(1024);
    auto place = [&](Model model, uint32_t seed, Vec3 front, Vec3 rear) {
        uint32_t paint = paints[mix(seed + 1) % std::size(paints)];
        if (model == Cargo && (seed & 1u))
            paint = 0xeeeae2;
        if (model == Shuttle)
            paint = (seed & 1u) ? 0xe9e5d8 : 0x3f6171;
        Vec3 direction = front - rear, center = (front + rear) * .5;
        out.push_back({float(center.x), float(center.y), float(center.z),
                       float(std::atan2(direction.x, -direction.z)),
                       float(std::atan2(direction.y, std::hypot(direction.x, direction.z))), paint, model});
    };
    for (const Lane& lane : lanes) {
        // Sample an unbounded line of vehicles directly at the requested
        // instant. Adjacent cells can vary their headway, never their order.
        double offset = std::fmod(seconds, 256. * lane.spacing / lane.speed) * lane.speed;
        double phase = offset + lane.spacing * fraction(lane.seed + 2);
        double extent = lane.road.back().distance;
        constexpr double extension = 42;
        int first = int(std::floor((-phase - extension) / lane.spacing)) - 1;
        int last = int(std::ceil((extent + extension - phase) / lane.spacing)) + 1;
        for (int j = first; j <= last; j++) {
            uint32_t seed = mix(lane.seed + (uint32_t(j) & 255u));
            double distance = phase + (j + .65 * (fraction(seed) - .5)) * lane.spacing;
            if (distance < -extension || distance > extent + extension)
                continue;
            Model model = types[(seed >> 8) % std::size(types)];
            double halfWheelbase = shapes[model].axle * .5;
            place(model, seed, lane.at(distance + halfWheelbase), lane.at(distance - halfWheelbase));
        }
    }
    if (terrain.bay.empty())
        return;
    const auto& loop = downtown.road;
    double period = loop.back().time, lap = loop.back().distance;
    auto contact = [&](double s) {
        Vec3 point = downtown.at(s < 0 ? s + lap : s > lap ? s - lap : s);
        point.y = elevation(terrain.bay, point.x, point.z, bayExtent) * .1;
        return point;
    };
    constexpr unsigned fleet = 20;
    for (unsigned i = 0; i < fleet; i++) {
        uint32_t seed = mix(i + 0xcfe241);
        Model model = types[seed % std::size(types)];
        if (model == Shuttle)
            model = Sedan;
        double t = std::fmod(seconds, period) + (i + fraction(seed) * .45) * (period / fleet);
        if (t >= period)
            t -= period;
        if (t < 0)
            t += period;
        auto b = std::lower_bound(loop.begin() + 1, loop.end() - 1, t,
                                  [](auto& s, double time) { return s.time < time; });
        auto a = b - 1;
        double dt = t - a->time, acceleration = (b->speed - a->speed) / (b->time - a->time);
        double distance = a->distance + dt * (a->speed + .5 * dt * acceleration);
        double halfWheelbase = shapes[model].axle * .5;
        place(model, seed, contact(distance + halfWheelbase), contact(distance - halfWheelbase));
    }
}
} // namespace frog
