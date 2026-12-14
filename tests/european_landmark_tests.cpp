#include "city_landmarks.hpp"
#include "observation_wheel.hpp"
#include "westminster.hpp"
#include "picking.hpp"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace frog;
using namespace frog::architecture;

namespace {
void check(bool ok, std::string_view site, std::string_view detail) {
    if (!ok)
        throw std::runtime_error(std::string(site) + " " + std::string(detail));
}
Vec3 positionOf(const LandmarkVertex& v) {
    return {v.x, v.y, v.z};
}

Landmark build(const Sight& site) {
    Builder b;
    b.name = site.name;
    double a = site.angle * rad;
    b.orient({}, {-std::sin(a), 0, std::cos(a)});
    b.start();
    site.build(b);
    check(b.meshes.size() == 1, site.name, "needs one culling unit");
    return std::move(b.meshes.front());
}

// Probe the actual triangles in model space, with the site's map rotation
// undone. Hit both faces so a backwards wall cannot hide a blocked opening.
struct Geometry {
    std::vector<Vec3> points;
    std::span<const uint32_t> indices;
    Geometry(const Sight& site, const Landmark& m) : indices(m.indices) {
        auto x = ring(-site.angle * rad), z = cross(x, up);
        for (const auto& v : m.vertices) {
            auto p = positionOf(v);
            points.push_back({dot(x, p), p.y, dot(z, p)});
        }
    }
    double hit(Vec3 from, Vec3 direction) const {
        double best = 1e6;
        for (size_t i = 0; i < indices.size(); i += 3) {
            auto a = points[indices[i]], u = points[indices[i + 1]] - a, v = points[indices[i + 2]] - a;
            auto s = from - a, p = cross(direction, v);
            double det = dot(u, p);
            if (std::abs(det) < 1e-10)
                continue;
            double x = dot(s, p) / det;
            if (x < 0 || x > 1)
                continue;
            auto q = cross(s, u);
            double y = dot(direction, q) / det;
            if (y < 0 || x + y > 1)
                continue;
            double distance = dot(v, q) / det;
            if (distance > 0)
                best = std::min(best, distance);
        }
        return best;
    }
    double height(double x, double z, double ceiling = 400.) const {
        return ceiling - hit({x, ceiling, z}, {0, -1, 0});
    }
};

void wheelMotion(const Sight& site, const Landmark& mesh) {
    auto x = ring(-site.angle * rad), z = cross(x, up);
    observation::Rotation quarter(450.), full(1800.);
    size_t fixed = 0, rim = 0, pod = 0, strips = 0;
    for (const auto& v : mesh.vertices) {
        Vec3 p = positionOf(v), q = quarter.point(v);
        check(length(full.point(v) - p) < 1e-6, site.name, "cycle drift");
        if (!observation::moving(v.material)) {
            check(length(p - q) < 1e-6, site.name, "moving fixed support");
            if (std::abs(dot(x, p)) < 4.17)
                check(std::abs(std::hypot(dot(p, z), p.y - 70.2) - 62.63) > 2.26, site.name,
                      "fixed support obstructs the capsule orbit");
            ++fixed;
        } else if (v.material & observation::capsule) {
            auto before = p - z * v.u - up * (70.2 + v.v);
            auto after = q - z * v.v - up * (70.2 - v.u);
            check(length(before - after) < .001 && std::abs(std::hypot(v.u, v.v) - 62.63) < .001, site.name,
                  "capsule floor tilts or leaves orbit");
            ++pod;
        } else {
            check(std::abs(dot(q, z) - (p.y - 70.2)) < .001 && std::abs(70.2 - q.y - dot(p, z)) < .001,
                  site.name, "spoke, rim or strip light broke loose");
            if ((v.material & 255u) == lamp)
                ++strips;
            ++rim;
        }
    }
    check(fixed && rim && pod && strips && mesh.lights.size() == 64,site.name,
          "missing animation group or rim lamp halo");
    for (const auto& bulb : mesh.lights)
        check(bulb.wheel && std::abs(std::hypot(dot(z,bulb.point),bulb.point.y-70.2)-60.19)<.001,
              site.name,"lamp must follow the outer chord");
    auto frame = tangent(site.at);
    auto eye = frame.up * radius + frame.world(x * -20. + up * 133.4);
    for (float time : {0.f, 28.125f, 56.25f, 1800.f}) {
        auto hit = pickLandmark(site, {}, eye, frame.world(x), time);
        check(bool(hit) == (time != 28.125f), site.name, "orbit selection missed capsule or hit empty space");
    }
}

void profile(const Sight& site, const Geometry& geom) {
    constexpr Vec3 east{1, 0, 0}, south{0, 0, 1};
    auto name = site.name;
    if (name == "Eiffel Tower") {
        for (double x : {-1., 1.})
            for (double z : {-1., 1.})
                check(geom.height(60. * x, 60. * z) > 1., name, "missing corner footing");
        check(site.south > 86. && geom.height(49., 85.5) < 5. && geom.height(49., 85.5) > 3., name,
              "misplaced southeast pavilion");
        check(geom.hit({.25, 26., -110}, south) > 220., name, "blocked beneath the arch");
        check(geom.hit({.25, 57.35, -110}, south) < 100., name, "missing first gallery");
        check(geom.height(.34, .22, 72.) < 0., name, "filled the first gallery court");
        check(geom.height(11., .14, 117.) > 115., name, "missing second gallery");
    } else if (name == "Tower Bridge") {
        check(site.crossing, name, "lost its water datum");
        check(geom.hit({1.32, 18., -194}, south) > 388., name, "obstruction across the traffic lanes");
        check(geom.hit({-91., 6., 0}, east) > 182., name, "blocked central channel");
        double last = 0;
        for (int z = -179; z <= 179; ++z) {
            double y = geom.height(2.3, z + .173, 18.);
            check(y > 7.6 && y < 14.1, name, "missing or displaced road surface");
            check(z == -179 || std::abs(last - y) < .16, name, "step in the deck");
            last = y;
        }
        for (double sign : {-1., 1.}) {
            check(geom.height(sign * 7.36, 1.) > 50., name, "missing overhead walkway");
            check(geom.height(5.39, sign * 41.3) > 74., name, "missing tower crest");
        }
    } else if (name == "London Eye") {
        // A ray along the spindle through the top of each gondola should
        // meet glazing, leaving the space between neighbouring pods clear.
        for (int j = 0; j < 64; j++) {
            double a = pi * j / 32.;
            auto d = geom.hit({-20., 70.2 + 63.2 * std::cos(a), 63.2 * std::sin(a)}, east);
            check((d < 30.) == (j % 2 == 0), name, "incorrect spacing of the 32 capsules");
        }
    } else if (name == "Palace of Westminster") {
        check(geom.hit({-53., 6., 127.45}, east) > 30., name, "State Entrance is obstructed");
        check(geom.hit({-53., 16.5, 127.45}, east) < 12., name, "State Entrance has no lintel");
        check(geom.hit({-90., 5., -141.}, east) > 175., name, "blocked Bridge Street");
        check(geom.hit({-48.2, 6., -137.}, south) > 40., name, "blocked New Palace Yard");
        check(geom.height(-4.65, 5.12) > 91. && geom.height(-24.93, 118.01) > 98. &&
                  geom.height(-34.37, 127.45) > 120.,
              name, "displaced central or south tower");
        check(geom.height(49., -57.) > .8 && geom.height(56., -57.) < 0., name, "misplaced terrace edge");
    } else if (name == "County Hall") {
        check(geom.hit({0., 6., 120.}, south * (-1.)) > 31., name, "blocked carriage entrance");
        check(geom.hit({0., 15., 120.}, south * (-1.)) < 8., name, "missing carriage arch");
        check(geom.hit({-58., 4., -116.}, south) > 230., name, "blocked South Bank promenade");
        check(geom.height(8., -48.) < 0. && geom.height(8., 55.) < 0., name, "covered light court");
        check(geom.height(0., -3.) > 56., name, "missing lantern");
        auto setback = geom.hit({-69., 16., .5}, east);
        check(setback > 39. && setback < 45., name, "incorrect curved colonnade");
    } else if (name == "Arc de Triomphe") {
        check(geom.hit({0, 19., -20.}, south) > 40., name, "blocked main arch");
        check(geom.hit({-26., 12., 0}, east) > 52., name, "blocked transverse arch");
        check(geom.hit({-26., 23., 0}, east) < 6., name, "missing transverse arch");
    } else if (name == "Notre-Dame de Paris") {
        for (double s : {-1., 1.})
            check(geom.height(-60.1, s * 13.79) > 68., name, "missing west tower");
        check(geom.height(0., 0.) > 95., name, "missing spire");
    } else if (name == "Louvre Pyramid") {
        for (int i : {0, 1, 3}) {
            auto p = ring(pi * (.25 + i * .5), 45.62);
            check(geom.height(p.x, p.z) > 2., name, "missing satellite pyramid");
        }
    }
}

size_t geometry(const Sight& site) {
    auto a = build(site), b = build(site);
    check(!a.vertices.empty() && !a.indices.empty() && a.indices.size() % 3 == 0, site.name,
          "incomplete mesh");
    check(a.indices == b.indices && a.vertices.size() == b.vertices.size() &&
              !std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(LandmarkVertex)),
          site.name, "nondeterministic mesh");
    double high = -1., low = 1e6;
    for (auto& v : a.vertices) {
        high = std::max(high, double(v.y));
        low = std::min(low, double(v.y));
        check(length(positionOf(v)) < 400. && std::isfinite(v.u) && std::isfinite(v.v), site.name,
              "invalid coordinates");
        auto m = v.material;
        if ((m & 0xffff0000u) == towerBridgeLight) {
            m &= 255u;
            check(site.name == "Tower Bridge" && (m == steel || m == matte) &&
                      std::abs(v.u)<28.72 && std::abs(v.v)<182.,site.name,"unexpected bridge floodlights");
        } else if (m == (palaceLight | fabric)) {
            check(site.name == "Palace of Westminster" && v.v >= 0 && v.v <= 3.66f &&
                      ((v.u >= 0 && v.u <= 7.32f) || (v.u >= 16 && v.u <= 23.32f)),
                  site.name, "invalid flag hoist");
            m = matte;
        } else if (m == (observation::rim | observation::fixed | steel)) {
            check(site.name == "London Eye", site.name, "unexpected axle material");
            m = steel;
        } else if (m == (palaceLight | ashlar) || m == (countyLight | ashlar)) {
            check((m == (countyLight | ashlar))
                      ? site.name == "County Hall"
                      : (site.name == "Palace of Westminster" || site.name == "Elizabeth Tower (Big Ben)"),
                  site.name, "incorrect night lighting");
            m = ashlar;
        } else if (observation::moving(m)) {
            m &= 255u;
            check(site.name == "London Eye" && (m == glass || m == steel || m == lamp), site.name,
                  "wheel overwrote another material's texture coordinates");
        }
        check(v.color < 0x1000000 &&
                  (m <= 6 || m == office || m == litOffice || m == clockHand || m == ashlar),
              site.name, "invalid material");
        check(std::abs(length({v.nx, v.ny, v.nz}) - 1.) < 1e-5, site.name, "invalid normal");
    }
    for (size_t i = 0; i < a.indices.size(); i += 3) {
        auto at = [&](int k) -> const LandmarkVertex& { return a.vertices.at(a.indices[i + k]); };
        auto p = positionOf(at(0)), q = positionOf(at(1)), r = positionOf(at(2));
        auto n = unit(cross(q - p, r - p));
        for (int j = 0; j < 3; ++j) {
            const auto& v = at(j);
            check(dot(n, {v.nx, v.ny, v.nz}) > .5, site.name, "inverted or degenerate triangle");
        }
    }
    check(low <= 0. && std::abs(high - site.at.alt) < .2, site.name,
          "height or footing does not match the pin");
    check(a.indices.size() / 3 < 100000, site.name, "triangle budget exceeded");
    if (site.name == "London Eye")
        wheelMotion(site, a);
    if (site.name == "Elizabeth Tower (Big Ben)") {
        auto hands = std::count_if(a.vertices.begin(), a.vertices.end(),
                                   [](const auto& v) { return v.material == clockHand; });
        check(hands == 64, site.name, "missing moving hands on the four dials");
    }
    profile(site, Geometry(site, a));
    return a.indices.size() / 3;
}
} // namespace
int main() {
    size_t total = 0;
    auto sites = europeanLandmarks();
    for (std::string_view name :
         {"Eiffel Tower", "Tower Bridge", "The Shard", "London Eye", "Elizabeth Tower (Big Ben)",
          "Palace of Westminster", "County Hall", "St Paul's Cathedral", "Arc de Triomphe",
          "Notre-Dame de Paris", "The Gherkin", "Louvre Pyramid"}) {
        check(std::count_if(sites.begin(), sites.end(), [&](const Sight& s) { return s.name == name; }) == 1,
              name, "missing or duplicated");
    }
    for (const auto& s : sites)
        total += geometry(s);
    check(total <= 450000, "European landmarks", "triangle budget exceeded");
    std::cout << sites.size() << " European landmarks, " << total << " triangles\n";
}
