#include "city_landmarks.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>

using namespace frog;

namespace {
void check(bool ok, const Sight& site, const char* condition) {
    if (!ok)
        throw std::runtime_error(std::string(site.name) + " failed " + condition);
}

// Invert the builder's rotation to compare a point to the measured plan.
Vec3 local(const Sight& site, Vec3 p) {
    double c = std::cos(site.angle * rad), s = std::sin(site.angle * rad);
    return {c * p.x + s * p.z, p.y, c * p.z - s * p.x};
}

Vec3 offset(const Sight& site, Geo position) {
    return {(position.lon - site.at.lon) * rad * radius * std::cos(site.at.lat * rad), 0.,
            (site.at.lat - position.lat) * rad * radius};
}

size_t validate(const Sight& site) {
    auto mesh = makeLandmark(site);
    const auto& vertices = mesh.vertices;
    check(mesh.name == site.name && !vertices.empty(), site, "named mesh");
    check(!mesh.indices.empty() && mesh.indices.size() % 3 == 0, site, "triangle list");
    check(mesh.indices.size() <= 3 * 100000, site, "per-site triangle budget");

    double top = -1., bottom = 1e5, foot = 0., neck = 0., gap = 1e5;
    Vec3 tip{};
    for (const auto& v : vertices) {
        Vec3 p{v.x, v.y, v.z};
        check(std::isfinite(v.x + v.y + v.z + v.u + v.v), site, "finite positions and UVs");
        check(std::abs(length({v.nx, v.ny, v.nz}) - 1.) < .001, site, "unit normals");
        if (p.y > top) {
            top = p.y;
            tip = p;
        }
        bottom = std::min(bottom, p.y);
        double r = std::hypot(p.x, p.z);
        if (p.y < 8.)
            foot = std::max(foot, r);
        if (p.y > 190. && p.y < 216.)
            neck = std::max(neck, r);
        if (p.y > 175.)
            gap = std::min(gap, std::abs(local(site, p).z));
    }
    check(bottom < 0. && std::abs(top - site.at.alt) < 5., site, "foundation and roof height");

    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        auto point = [&](size_t k) {
            const auto& v = vertices.at(mesh.indices[i + k]);
            return Vec3{v.x, v.y, v.z};
        };
        auto normal = architecture::cross(point(1) - point(0), point(2) - point(0));
        double area2 = length(normal);
        check(area2 > 1e-8, site, "nondegenerate triangles");
        for (size_t k = 0; k < 3; ++k) {
            const auto& v = vertices[mesh.indices[i + k]];
            check(dot(normal, {v.nx, v.ny, v.nz}) > .5 * area2, site, "winding and normals");
        }
    }

    if (site.name == "NTT Docomo Yoyogi Building") {
        unsigned hands=0, beams=0;
        double westSpan=0.,eastSpan=0.;
        for (auto& v:vertices) {
            auto p=local(site,{v.x,v.y,v.z});
            if ((v.material&0xffff0000)==0x594f0000) {
                check(p.y>166 && p.y<216,site,"lights below setback or on radio mast");
                ++beams;
            }
            if ((v.material&0xffff0000)!=0x59430000)continue;
            check(p.z< -20.,site,"clock must face north");
            if ((v.material&255)==architecture::clockHand)++hands;
            if(std::abs(p.y-146.4)>.99)continue;
            if(p.x<0.)westSpan=std::max(westSpan,-p.x);
            else eastSpan=std::max(eastSpan,p.x);
        }
        check(beams>80 && hands==16,site,"illuminated setbacks and both clock pointers");
        check(westSpan>7.5 && westSpan+.10<eastSpan,site,"III west and wider IX east on clock");
    }
    if (site.name == "Tokyo Tower") {
        check(foot > 55. && neck > 6. && neck < 14., site, "splayed feet and tapered lattice");
        auto footing = local(site, offset(site, {35.658081, 139.745571, 0.}));
        check(std::abs(footing.x - 41.) < 2. && std::abs(footing.z - 41.) < 2., site, "footing location");
    }
    if (site.name == "Tokyo Metropolitan Government Building")
        check(gap > 6. && gap < 12., site, "separated upper towers");
    if (site.name.starts_with("UniCredit Tower")) {
        auto plaza = local(site, offset(site, {45.48352, 9.18937, 0.}));
        check(std::abs(plaza.x) < 1. && plaza.z > 57. && plaza.z < 61., site, "shared plaza centre");
        if (site.name == "UniCredit Tower") {
            auto mast = offset(site, {45.483617, 9.190068, 0.});
            check(std::hypot(tip.x - mast.x, tip.z - mast.z) < 2., site, "spire above rounded bay");
        }
    }
    return mesh.indices.size() / 3;
}
} // namespace

int main() {
    try {
        size_t triangles = 0, tokyo = 0, milan = 0;
        for (const auto& site : pacificLandmarks()) {
            triangles += validate(site);
            tokyo += site.city == "Tokyo";
            milan += site.city == "Milan";
        }
        if (tokyo < 4 || milan < 8 || triangles > 380000)
            throw std::runtime_error("Tokyo and Milan coverage or triangle budget");
        std::printf("%zu Tokyo and %zu Milan landmarks, %zu triangles\n", tokyo, milan, triangles);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
