#include "coast.hpp"
#include "world.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace frog;
int main(int argc, char** argv) {
    auto check = [](bool ok, const char* msg) {
        if (!ok)
            throw std::runtime_error(msg);
    };
    std::vector<uint8_t> synthetic(coastBytes);
    for (int i : {1023, 1024})
        for (int j : {1023, 1024}) {
            auto k = (j * coastSide + i) * 4;
            synthetic[k] = i == 1023 ? 31 : 32;
            synthetic[k + 1] = i == 1023 ? 255 : 1;
            synthetic[k + 2] = j == 1023 ? 0 : 255;
            synthetic[k + 3] = 153;
        }
    auto s = shoreAt(synthetic, 0, 0);
    check(s.distance == 0 && s.depth == 16.f && std::abs(s.exposure - .6f) < 1.e-5,
          "Incorrect shoreline decode at a byte carry");
    check(shoreAt(synthetic, -1., 0).distance < 0 && shoreAt(synthetic, 1., 0).distance > 0,
          "Signed shoreline direction");
    check(shoreAt(synthetic, -1.e7, 1.e6).depth == 0, "Edge clamp");
    bool rejected = false;
    try {
        shoreAt({}, 0, 0);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    check(rejected, "Truncated chart accepted");
    if (argc != 2)
        throw std::invalid_argument("Supply data directory");
    std::filesystem::path path(argv[1]);
    check(coastalMap(path, {}).empty(), "No Bay pack must retain the analytic ocean");
    check(surveyHeight({}, -7339.25, 1622.25, 3.) == 3., "Missing survey changed terrain");
    auto survey = coastalSurvey(path);
    if (!survey.empty()) {
        check(std::abs(surveyHeight(survey, -7425.75, 1405.25, 0.) - 15.86) < .12, "North stack");
        check(std::abs(surveyHeight(survey, -7339.25, 1622.25, 0.) - 18.46) < .12, "South stack");
        check(surveyHeight(survey, -7368., 1500., 3.) == 0., "Blocked tidal channel");
        check(surveyHeight(survey, -7010., 1336., 5.) == 5. &&
              surveyHeight(survey, -7051., 1351., 7.) == 7., "Survey escaped the headland");
        Terrain t;
        std::vector<uint16_t> masked(resolution * resolution, 3);
        t.bay = masked;
        t.survey = survey;
        Geo summit{bayLat - 1622.25 / (radius * rad),
                   bayLon - 7339.25 / (radius * rad * std::cos(bayLat * rad)), 0.};
        check(std::abs(t.surface(summit) - 18.46) < .12, "Camera not using lidar elevation");
    }
    if (!std::filesystem::exists(path / "bay.coast.bin"))
        return 0;
    std::vector<uint16_t> h(resolution * resolution);
    std::ifstream f(path / "bay.h16.bin", std::ios::binary);
    check(bool(f.read(reinterpret_cast<char*>(h.data()), h.size() * 2)), "Missing Bay heights");
    auto original = h;
    auto map = coastalMap(path, h);
    auto point = [&](double lat, double lon) {
        auto p = bayChart({lat, lon, 0});
        return shoreAt(map, p.x, p.z);
    };
    auto ocean = point(37.764, -122.520);
    auto gate = point(37.819, -122.478);
    auto dock = point(37.796, -122.391);
    check(ocean.exposure > .92 && ocean.depth > 6 && ocean.depth < 16 && ocean.distance > 450,
          "Offshore control point");
    check(gate.depth > 40 && gate.exposure > .12 && gate.exposure < .6, "Golden Gate narrows");
    check(dock.depth > 1 && dock.exposure < .14, "Ferry slip shelter");
    check(point(37.760, -122.5115).distance < 0, "Distance sign on the beach");
    size_t changed = 0;
    for (size_t i = 0; i < h.size(); ++i) {
        if (h[i] == original[i])
            continue;
        ++changed;
        check(h[i] < original[i] && h[i] > 0 && original[i] < 43, "Covered dry ground or moved a dune");
        check(i % resolution < 1190 && i / resolution > 2230, "Grade escaped the beach");
    }
    check(changed > 100 && changed < 25000, "Beach grade outside expected reach");
    std::cout << changed << " beach postings blended, full water mask preserved\n";
}
