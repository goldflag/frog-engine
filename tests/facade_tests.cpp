#include "city_stream.hpp"
#include "bay_fronts.hpp"
#include "facade_details.hpp"
#include "regions.hpp"
#include "shop_signs.hpp"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace {
using namespace frog;
void require(bool ok, const char* reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
bool near(float a, float b) {
    return std::abs(a - b) < .001f;
}
bool same(const std::vector<FacadePart>& a, const std::vector<FacadePart>& b) {
    return a.size() == b.size() &&
           (a.empty() || !std::memcmp(a.data(), b.data(), a.size() * sizeof(FacadePart)));
}

// Clockwise in the east/south chart. A view down +Z sees the first edge.
struct Street {
    std::array<CityEntry, 2> entries;
    CityMap map{};
    Frame f{};
    FacadeDetails details;
    std::vector<FacadePart> out;
    explicit Street(Geo at = {48.862, 2.35}) {
        f.camera = position(at.lat, at.lon, 3);
        f.eye.y = 3;
        f.site = {0, -15, float(radius * std::cos(at.lat * rad)), 4};
        f.forwardTime = {0, 0, 1, 0};
        f.rightTan = {1, 0, 0, 1.15f};
        f.upTan = {0, 1, 0, .60f};
        f.viewport = {1920, 1080, 0, .5f};
        for (uint32_t i = 0; i < 2; ++i) {
            auto& e = entries[i];
            e.tile = std::make_unique<VectorTile>();
            e.tile->origin = at;
            e.tile->span = 2048;
            e.tile->key = e.key = {14, int(i) + 7020, 4510};
            map.transform[i] = {0, 0, 1, 1};
            map.counts[i] = {uint32_t(e.key.x), uint32_t(e.key.y), 0, 0};
        }
    }
    Building& add(uint32_t slot = 0, uint32_t seed = 3, float h = 18.65f, float center = 0, float left = -6,
                  float right = 6) {
        auto& tile = *entries[slot].tile;
        uint32_t first = uint32_t(tile.points.size());
        tile.points.insert(tile.points.end(),
                           {{left, center}, {right, center}, {right, center + 8}, {left, center + 8}});
        ++map.counts[slot][2];
        return tile.buildings.emplace_back(Building{{(left + right) * .5f, h, center + 4, 24},
                                                    {1, 0, (right - left) * .5f, 4},
                                                    first,
                                                    4,
                                                    0,
                                                    1,
                                                    seed,
                                                    0xc8b79a,
                                                    -2.2f,
                                                    0,
                                                    {}});
    }
    void road(float distance = 9, uint32_t flags = 0) {
        auto pack = [](float x, float z) {
            return uint32_t(24576 + 16 * x) | (uint32_t(24576 + 16 * z) << 16);
        };
        entries[0].tile->streets.push_back({pack(-125, -distance), pack(125, -distance), 800u | flags, 89});
    }
    void draw(Terrain terrain = {}) {
        details.sample(entries, map, f, terrain, out);
        require(out.size() <= maxFacadeDetails, "instance budget");
        for (auto& p : out) {
            require(((p.kind >= 16 && p.kind <= 31) || (p.kind >= 40 && p.kind <= 48)) &&
                        (p.kind == 23 || p.rgb <= 0xffffffu),
                    "material kind and RGB");
            require(p.building / maxVectorBuildings < entries.size() &&
                        p.building % maxVectorBuildings < map.counts[p.building / maxVectorBuildings][2],
                    "live parent");
            require(std::isfinite(p.center.x + p.center.y + p.center.z + p.center.w + p.axes.z + p.axes.w) &&
                        p.center.w > 0 && p.axes.z > 0 && p.axes.w > 0 &&
                        near(p.axes.x * p.axes.x + p.axes.y * p.axes.y, 1),
                    "finite positive bounds and tangent");
        }
    }
    int count(uint32_t kind, uint32_t flag = 0) const {
        return int(std::count_if(out.begin(), out.end(),
                                 [=](auto& p) { return p.kind == kind && (p.seed & flag) == flag; }));
    }
};

void proportions() {
    Street s;
    auto& b = s.add(1);
    b.paint |= 0x10000000u;
    s.road();
    s.draw();
    require(s.count(18) == 1 && s.count(20) == 1 && s.count(21) > 45, "Paris shop, shade and pickets");
    float pitch = 2.15f + .78f * (b.seed & 255u) / 255.f, rise = b.center.y / 5;
    unsigned decks = 0;
    for (auto& p : s.out) {
        require(p.building == maxVectorBuildings, "page-relative parent index");
        if (p.kind == 20) {
            float cell = (p.center.x + 6.f) / pitch;
            require(near(cell - std::floor(cell), .5f), "door on a shader opening");
            require(p.center.y - p.center.w < 0, "threshold reaches the footing");
        }
        if (p.kind == 18 || p.kind == 20)
            require(p.center.z + p.axes.w > 0 && p.center.z - p.axes.w < 0, "fixture intersects facade");
        if (p.kind == 16 && near(p.center.w, .0805f) && p.axes.z > 5) {
            float floor = (p.center.y + p.center.w + .036f) / rise - .237f;
            require(near(floor, 2) || near(floor, 4), "balcony floor aligned to shader sill");
            ++decks;
        }
    }
    require(decks == 2, "paired balconies on a five-storey street");
    auto original = s.out;
    s.f.forwardTime.w = 1032;
    s.draw();
    require(same(s.out, original), "not driven by the clock");
    s.f.site.y = -171;
    s.draw();
    require(s.out.size() < original.size() && !s.count(21), "thin trim retires before the building");
    s.f.site.y = -15;
    s.draw();
    require(same(s.out, original), "deterministic on return");
    s.f.site.x += 3060;
    s.f.site.y += 2140;
    for (auto& tr : s.map.transform) {
        tr.x += 3060;
        tr.y += 2140;
    }
    s.draw();
    require(same(s.out, original), "anchor change leaves tile geometry stable");
}

void neighbours() {
    Street alley;
    alley.add();
    alley.add(1, 3, 18, -9);
    alley.draw();
    require(!alley.out.empty(), "clear side of alley");
    for (auto& p : alley.out)
        if (p.building == 0 && p.center.z < 0)
            require(p.axes.w - p.center.z < .5f, "opposite projections cannot meet");
    Street shared;
    shared.add();
    shared.add(1, 3, 18, -8);
    shared.draw();
    for (auto& p : shared.out)
        require(p.building != 0 || p.center.z > 0, "no party wall projections across pages");
    Street podium;
    podium.add(0, 3, 4);
    podium.add(1, 5, 23);
    podium.road();
    podium.draw();
    require(podium.count(20) == 1, "one entrance for co-located building parts");
    for (auto& part : podium.out)
        if (part.kind == 20)
            require(part.building == maxVectorBuildings, "the taller grounded part owns the shared frontage");
    Street split({45.465, 9.189});
    split.add(0, 3, 18.65f, 0, -8, 8);
    float joint = -8.f + 3.f * (2.15f + .78f * 3.f / 255.f);
    split.add(1, 4, 12, -8, joint - .012f, joint + 2);
    split.draw();
    bool resumed = false;
    for (auto& part : split.out) {
        if (part.building != 0 || part.center.z >= 0)
            continue;
        float w = std::abs(part.axes.x) * part.axes.z + std::abs(part.axes.y) * part.axes.w;
        resumed |= part.center.x - w >= joint + 2;
        require(part.center.x + w <= joint - .012f || part.center.x - w >= joint + 2,
                "Both runs of an internal panel keep clear of an adjacent wall");
    }
    require(resumed, "An obstruction should leave the later bays usable");
    Street tight;
    tight.add();
    tight.road(4.875f);
    tight.draw();
    require(tight.count(18) == 0 && tight.count(20) == 1, "door without a projecting canopy");
    for (auto& p : tight.out)
        require(p.axes.w - p.center.z < .56f, "kerb margin");
    Street corner;
    corner.add().paint |= 0x10000000u;
    corner.add(1, 5, 8.f, -8.f, -7.f, -4.5f);
    corner.road();
    corner.draw();
    bool fitted = false;
    for (auto& p : corner.out) {
        if (p.building || p.center.z >= 0 || !near(p.axes.x, 1))
            continue;
        fitted |= p.kind == 20;
        require(p.center.x - p.axes.z > -4.5f, "An end bay projects into a return");
    }
    require(fitted, "The clear part of a frontage should still have an entrance");
    auto original = corner.out;
    corner.draw();
    require(same(original, corner.out), "An occupied corner moved after the clearance test");
    Street rail;
    rail.add();
    rail.road(9, 1u << 13);
    rail.draw();
    require(!rail.count(18) && !rail.count(19) && !rail.count(20), "railway is not a retail frontage");
}

void localCharacter() {
    Street soho({40.722, -74.001});
    soho.add();
    soho.road();
    soho.draw();
    int stringers = 0;
    for (const auto& p : soho.out)
        if (p.kind == 22 && near(p.center.w, .0545f)) {
            ++stringers;
            for (float s : {-1.f, 1.f}) {
                float end = p.center.y + s * p.axes.z;
                require(std::any_of(soho.out.begin(), soho.out.end(),
                                    [&](auto& deck) {
                                        return deck.kind == 21 && near(deck.center.w, .048f) &&
                                               near(deck.center.y + deck.center.w, end);
                                    }),
                        "stringers reach both landing surfaces");
            }
        }
    require(stringers == 6, "three connected stair runs");
    Street times({40.758, -73.98535});
    times.add();
    times.road();
    times.draw();
    require(times.count(19, 1u << 30) >= 1 && !times.count(21), "billboard on its own frontage");
    Street tokyo({35.6595, 139.7005});
    tokyo.add(0, 34);
    tokyo.road();
    tokyo.draw();
    require(tokyo.count(19, 1u << 29) >= 1, "vertical sign");
    for (auto& p : tokyo.out)
        if (p.kind == 19 && (p.seed & (1u << 29)))
            require(near(p.axes.x, 0) && near(p.axes.y, -1), "blade has a street-facing return");
    uint32_t seen = 0;
    for (auto& p : tokyo.out)
        if (p.kind == 19) {
            auto mask = 1u << (p.seed % 16u);
            require(!(mask & seen), "no repeated lettering on the same sign stack");
            seen |= mask;
        }
    for (auto display : shopSigns.displays) {
        require((display.bits >> 24) <= ShopWindow::Lobby, "display uses a known room");
        for (int shift : {0, 8, 16})
            require(((display.bits >> shift) & 255u) < std::size(shopSigns.displays),
                    "display uses a known model");
    }
    for (auto [word, item] : {std::pair{3u, ShopWindow::Bakery}, std::pair{10u, ShopWindow::Nursery},
                              std::pair{14u, ShopWindow::Ramen}}) {
        Street shop({37.764, -122.424});
        shop.add(0, (word << 8u) | 3u).equipment.w = float(architecture::California);
        shop.road();
        shop.draw();
        require(shop.count(23) > 0, "commercial California frontage");
        for (auto& p : shop.out)
            if (p.kind == 23)
                require(((p.seed >> 8u) & 31u) == item, "display matches the California sign");
    }
    Street ramen({35.6595, 139.7005});
    ramen.add(0, (6u << 8u) | 3u);
    ramen.road();
    ramen.draw();
    require(ramen.count(47) == 4 && ramen.count(46) >= 24, "restaurant curtain and paper shades");
    for (auto& p : ramen.out)
        if (p.kind == 20 || p.kind == 23)
            require(((p.seed >> 8u) & 31u) == ShopWindow::Ramen, "restaurant windows match the posted trade");
        else if (p.kind == 46 || p.kind == 47)
            require(p.center.y - p.center.w >= 2.f && p.axes.w - p.center.z < .8f,
                    "lantern rail and curtains leave a clear entrance");
    Street london({51.512, -.14});
    auto& b = london.add(0, 3, 10);
    b.paint |= 0x29000000u;
    london.road();
    london.draw();
    bool chimney = false, eaves = false;
    for (auto& p : london.out) {
        if (p.center.y > b.center.y) {
            chimney = true;
            require(std::abs(p.center.x) + p.axes.z < 6 && std::abs(p.center.z - 4) + p.axes.w < 4,
                    "stack contained in roof");
        }
        if (p.center.z < 0 && p.axes.z > 5 && near(p.center.y, 10 - .42f * 4 - .065f))
            eaves = true;
    }
    require(eaves && chimney, "gable eaves and chimney pots");
}

void shopWindows() {
    Street regent({51.511, -.14});
    auto& b = regent.add(0, 3);
    b.paint |= 0x20000000u;
    b.equipment.w = float(architecture::Britain | (uint32_t(architecture::Limestone) << 4));
    regent.road();
    regent.draw();
    require(regent.count(20) == 1 && regent.count(23, 1u << 30) == 4, "entrance and arched shop windows");
    uint32_t mask{}, room{}, entrance{}, lettering{};
    float doorDepth{}, glassDepth{};
    float pitch = 2.15f + .78f * (b.seed & 255u) / 255.f;
    for (auto& part : regent.out) {
        if (part.kind == 19) {
            require(((part.seed >> 24) & 15u) == architecture::Britain, "sign carries the region code");
            continue;
        }
        if (part.kind != 20 && part.kind != 23)
            continue;
        if (part.rgb >> 24u) {
            require(part.kind == 23 && (part.rgb >> 28u) == architecture::Britain,
                    "gilded window lettering uses the local vocabulary");
            ++lettering;
        }
        auto key = part.seed;
        uint32_t i = (key >> 16) & 7u;
        require(((key >> 19) & 7u) == 5 && i < 5, "pane belongs to a shop bay");
        require(near(part.center.x + 6, (float(i) + .5f) * pitch), "pane is centred on opening");
        require(std::abs(float(key & 255u) / 64.f - pitch) <= .008f, "room uses shader pitch");
        uint32_t interior = key & ~(7u << 16 | 1u << 30);
        require(!mask || interior == room, "one continuous room across entrance and surrounding glass");
        room = interior;
        mask |= 1u << i;
        if (part.kind == 20) {
            entrance = i;
            doorDepth = part.axes.w - part.center.z;
        } else {
            glassDepth = part.axes.w - part.center.z;
        }
    }
    require(((room >> 13) & 7u) == entrance, "display layout clears the real entrance bay");
    require(near(glassDepth - doorDepth, .144f), "display case projects ahead of the doorway");
    require(regent.count(41) && regent.count(42), "shopfront soffit and raised panels");
    require(mask == 31 && regent.count(19), "all five bays and a fascia");
    require(lettering == 1, "a single name on the main display");
    Street alley({35.66, 139.72});
    alley.add(0, 3, 12).paint |= 0x01000000u;
    alley.road();
    alley.draw();
    require(alley.count(20, 1u << 31) == 1 && !alley.count(23), "panelled door on residential street");
    require(alley.count(29), "condenser on apartment balcony");
}

void pavement() {
    struct Grade final : HeightLayer {
        double slope = .026;
        double sample(Geo at, double, double) const override {
            return 18. + (at.lat - 48.862) * radius * rad * slope;
        }
    } grade;
    auto check = [&](float distance, bool seats) {
        Street street;
        auto& b = street.add(0, (4u << 8) | 3u); // Paris bistro
        b.paint |= 0x10000000u;
        street.road(distance);
        street.f.eye.y = 21;
        street.draw(Terrain{.pages = &grade});
        require(street.count(20) == 1 && street.count(23) == 4, "one recessed door and four display bays");
        require((street.count(43) > 0) == seats, "seating needs a level, broad pavement");
        require(street.count(44) > 0 && street.count(45) > 0, "bistro menu and light on the pier");
        float entrance = 0, pane = 0;
        float pitch = 2.15f + .78f * (b.seed & 255u) / 255.f;
        float threshold = float(4.24 * grade.slope);
        for (const auto& part : street.out) {
            if (part.kind == 20) {
                entrance = part.center.x;
                pane = part.axes.w - part.center.z;
                require(near(part.center.y - part.center.w + .18f, threshold), "door follows the pavement");
            }
            if (part.kind == 23) {
                require(near(part.center.y - part.center.w * (2.f * .531f / .803f), threshold),
                        "room and entrance use the same datum");
                require(near((part.axes.w - part.center.z) - pane, .144f), "door set back from displays");
            }
        }
        unsigned tables = 0, backs = 0;
        for (const auto& part : street.out) {
            if (part.kind != 43)
                continue;
            require(std::abs(part.center.x - entrance) - part.axes.z > .5f * pitch,
                    "seating must leave the entrance bay clear");
            require(part.axes.w - part.center.z < 1.12f, "chair or table projects into the walking lane");
            backs += part.seed == 4;
            if (part.seed == 3 && part.axes.z > .29f) {
                ++tables;
                require(near(part.center.y, float(4.66 * grade.slope) + .753f),
                        "table rests on the local grade");
            }
        }
        if (seats)
            require(tables && backs == 2 * tables, "two chairs per cafe table");
    };
    check(9.f, true);
    check(7.2f, false);
    grade.slope = .153;
    check(9.f, false);
}

void regionalSections() {
    Street paris;
    auto& b = paris.add(0, 3, 21.15f);
    b.paint |= 0x10000000u;
    auto section = architecture::Roofline{architecture::Sloping, 1.25f, 2.5f};
    b.equipment.w = float(section.packed() | architecture::Paris);
    paris.road();
    paris.draw();
    bool stack = false, cornice = false;
    float eaves = b.center.y - architecture::roofRise(b);
    require(paris.count(27) && paris.count(28), "iron tracery and planted balustrades");
    for (auto& p : paris.out) {
        if (p.center.z > 0 && p.kind == 16 && p.center.w > 1)
            stack |= p.center.y - p.center.w < eaves && p.center.y + p.center.w > b.center.y;
        if (p.center.z >= 0)
            continue;
        require(p.center.y + p.center.w <= eaves + .001f, "projection respects the lowered wall plate");
        if (p.axes.z > 5 && near(p.center.y + p.center.w, eaves))
            cornice = true;
    }
    require(stack && cornice, "stack reaches the sloping roof and cornice meets eaves");

    Street grindelwald({46.623, 8.04});
    auto& chalet = grindelwald.add(0, 17, 11.8f);
    chalet.paint |= 0x09000000u;
    chalet.equipment.w = float(architecture::Alpine);
    grindelwald.road();
    grindelwald.draw();
    require(grindelwald.count(24) && grindelwald.count(25) && grindelwald.count(28),
            "timber galleries, shutters and flower boxes");
    for (auto& p : grindelwald.out)
        require(p.center.y + p.center.w < chalet.center.y, "balconies clear the gable");

    Street steiner({37.776, -122.433});
    auto& house = steiner.add(0, 17, 9.15f);
    house.paint |= 0x01000000u;
    house.equipment.w = float(architecture::California);
    steiner.road();
    steiner.draw();
    require(steiner.count(30) == 4 && steiner.count(31) == 16, "two splayed bays and trim per upper floor");
    for (auto& p : steiner.out)
        if (p.kind == 30 || p.kind == 31)
            require(p.center.z + p.axes.w > 0 && p.center.z - p.axes.w < -.4f &&
                        p.center.y + p.center.w <= house.center.y,
                    "splayed windows join the wall and fit under the roof");
    Street duplex({42.38, -71.108});
    auto& decker = duplex.add(0, 13, 11.0f, 0, -4.46f, 4.46f);
    decker.paint |= 0x09000000u;
    decker.equipment.w = float(architecture::HouseRoof{2.f, 0}.packed() | architecture::NorthAmerica |
                               (uint32_t(architecture::Siding) << 4));
    duplex.road(11.f);
    duplex.draw();
    int posts = 0, pickets = 0;
    for (auto& p : duplex.out) {
        require(p.center.y + p.center.w <= 9.01f, "Porch intersects the residential roof");
        if (p.center.z >= -.8f || p.kind != 24u)
            continue;
        posts += p.center.w > 3.f;
        pickets += p.axes.z < .04f && p.center.w > .38f;
    }
    require(posts == 3 && pickets > 24, "Timber gallery lost its posts or balusters");
    Street milan({45.465, 9.189});
    milan.add(0, 3);
    milan.road();
    milan.draw();
    require(milan.count(25) && milan.count(27), "Italian shutters and individual iron balconies");
    Street modern({45.465, 9.189});
    modern.add(0, 2051);
    modern.road();
    modern.draw();
    require(!modern.count(25), "no room for shutters on a ribbon window");
}

void roofDetails() {
    Street court;
    auto& b = court.add(0, 17, 22.f);
    b.paint |= 0x10000000u;
    auto section = architecture::Roofline{architecture::Mansard, 3.f, 3.5f};
    b.equipment.w = float(section.packed() | architecture::Paris | (uint32_t(architecture::Zinc) << 7));
    court.draw();
    int fronts = 0;
    for (auto& part : court.out) {
        if (part.kind != 30)
            continue;
        require(part.center.y - part.center.w > b.center.y - section.rise &&
                    part.center.y + part.center.w < b.center.y && std::abs(part.center.x) < 6 &&
                    std::abs(part.center.z - 4.f) < 4,
                "Dormer should stand on the lower roof pitch inside the footprint");
        if (near(part.axes.x, 1.f)) {
            float x = (part.center.x + 6.f) / 3.f;
            require(near(x - std::floor(x), .5f), "Dormer aperture must match the four distant bays");
            ++fronts;
        }
    }
    require(fronts >= 2, "No dormers in the first street-facing pitch");
    auto first = court.out;
    court.f.site.y = -192;
    court.draw();
    require(!court.count(30), "Dormers should yield to roof shading at distance");
    court.f.site.y = -15;
    court.draw();
    require(same(first, court.out), "Dormer placement changed on return");

    Street office({40.748, -73.989});
    auto& tower = office.add(0, 1u << 20, 52.f);
    tower.paint |= 0x04000000u;
    tower.equipment.w = float(architecture::NewYork | (uint32_t(architecture::Glazing) << 4));
    office.road();
    office.f.site.y = -82; // Keep the roof inside the camera's vertical angle.
    office.draw();
    int plates = 0, parapets = 0;
    for (auto& part : office.out) {
        if (part.kind != 16 || part.axes.z < 2.f)
            continue;
        plates += near(part.center.w, .191f);
        parapets += part.center.y > tower.center.y;
    }
    require(plates > 2 && parapets >= 4, "Ribbon wall needs projecting floor plates and roof coping");
}

void rotationAndDensity() {
    Street street;
    street.add().paint |= 0x10000000u;
    street.road();
    auto& t = *street.entries[0].tile;
    // Rotate the complete scene by one quarter turn. A yaw change must
    // not rotate the shop independently of its wall.
    for (auto& q : t.points)
        q = {-q.z, q.x};
    auto& b = t.buildings.front();
    b.center = {-4, b.center.y, 0, b.center.w};
    b.axes = {0, 1, 6, 4};
    auto turn = [](uint32_t p) { return (49152u - (p >> 16)) | (p << 16); };
    auto& line = t.streets.front();
    line.a = turn(line.a);
    line.b = turn(line.b);
    street.f.site.x = 15;
    street.f.site.y = 0;
    street.f.rightTan = {0, 0, 1, 1.15f};
    street.f.forwardTime = {-1, 0, 0, 0};
    street.draw();
    require(street.count(18) == 1, "rotated shop facing a road");
    for (auto& part : street.out)
        if (part.kind == 18)
            require(near(part.axes.x, 0) && near(part.axes.y, 1) && part.center.x > 0,
                    "outward depth follows local winding");

    Street acute;
    auto& wedge = acute.add();
    wedge.count = 3;
    wedge.center.z = .5f;
    wedge.axes.w = .5f;
    acute.entries[0].tile->points = {{-6, 0}, {6, 0}, {6, 1}};
    acute.draw();
    bool tested = false;
    for (auto& p : acute.out)
        if (p.kind == 16 && p.axes.z > 5 && p.center.z < 0) {
            float inset = p.center.z + p.axes.w;
            float offset = p.center.x - p.axes.z + 6;
            require(inset > 0 && inset < offset / 12.f, "fixing fits in the acute end of the parcel");
            tested = true;
        }
    require(tested, "cornice follows a triangular wall");

    Street corner;
    corner.add();
    corner.road();
    // A perpendicular kerb is 10 cm beyond the right edge. The panel
    // should not be allowed to project towards this road from its corner.
    auto pack = [](float z) { return uint32_t(24576 + 162) | (uint32_t(24576 + 16 * z) << 16); };
    corner.entries[0].tile->streets.push_back({pack(-45), pack(45), 800, 17});
    corner.draw();
    for (auto& p : corner.out) {
        float w = std::abs(p.axes.x) * p.axes.z + std::abs(p.axes.y) * p.axes.w;
        require(p.center.x + w <= 162.f / 16.f - 4.f - .33f, "kerb allowance at a cross street");
    }
    require(corner.count(20) == 1, "An entrance fits farther down the street");

    Street dense;
    dense.f.rightTan.w = 2;
    for (int z = 0; z <= 10; ++z)
        for (int x = -5; x <= 5; ++x)
            dense.add(0, 31 + z * 13 + x, 18.65f, z * 12.f, 15.f * x - 6, 15.f * x + 6).paint |= 0x10000000u;
    dense.draw();
    require(dense.out.size() > maxFacadeDetails - 1024, "dense frame reaches budget");
    auto full = dense.out;
    dense.draw();
    require(same(full, dense.out), "stable culling when the instance buffer fills");
}

void paging() {
    Street s;
    auto& b = s.add(1, 0xc7b745acu, 54);
    b.paint |= 1u << 26;
    s.road();
    s.draw();
    require(s.count(20) == 2, "curtain-wall entrances on a two-tenant frontage");
    s.map.transform[1].w = .1f;
    s.draw();
    require(s.out.empty(), "parent hidden by streaming fade");
    s.map.transform[1].w = 1;
    s.draw();
    require(!s.out.empty(), "parent restored");
    s.f.forwardTime.z = -1;
    s.draw();
    require(s.out.empty(), "out of view");
    s.f.forwardTime.z = 1;
    s.f.site.w = 1;
    s.draw();
    require(s.out.empty(), "no intrusion into a baked district");
    s.f.site.w = 4;
    s.entries[1].tile.reset();
    s.draw();
    require(s.out.empty(), "eviction");
    Street part;
    part.add().base = 9;
    part.road();
    part.draw();
    require(part.out.empty(), "no second entrance on an elevated part");
}

// One complete, synthetic row of BC5 road blocks. The near edge is at
// z=-6 m. Selectors straddle byte boundaries within each 4 x 4 block.
using BayRoads = std::array<uint8_t, 32 * 32>;
void selectors(uint8_t* channel, std::array<unsigned, 4> rows, bool vertical = false) {
    uint64_t mask = 0;
    for (unsigned i = 0; i < 16; ++i)
        mask |= uint64_t(rows[vertical ? i % 4 : i / 4]) << (3 * i);
    for (unsigned j = 0; j < 6; ++j)
        channel[2 + j] = uint8_t(mask >> (8 * j));
}
BayRoads bayRoads(uint8_t width = 45) {
    BayRoads image{};
    for (int x = 0; x < 32; x += 4) {
        auto* block = image.data() + 32 * 12 + x * 4;
        block[0] = 173;
        block[1] = 68;
        selectors(block, {0, 3, 5, 7});
        block[8] = block[9] = width;
    }
    return image;
}

void roadDecoding() {
    auto image = bayRoads();
    auto* channel = image.data() + 32 * 12 + 4 * 12 + 8;
    channel[0] = 20;
    channel[1] = 120;
    selectors(channel, {2, 5, 6, 7});
    bay::RoadMap roads;
    roads.assign(image, 32);
    require(near(roads({-1.5f, -10.5f}).curb, -4.5f) && near(roads({-1.5f, -1.5f}).curb, 4.5f),
            "BC5 seven-step interpolation and signed curb distance");
    require(near(roads({0, -6}).curb, 0) && near(roads({1.5f, -6}).half, 4.5f),
            "bilinear curb across patch boundary");
    require(near(roads({-1.5f, -10.5f}).half, 4) && near(roads({-1.5f, -7.5f}).half, 10) &&
                near(roads({-1.5f, -4.5f}).half, 0) && near(roads({-1.5f, -1.5f}).half, 25.5f),
            "BC5 five-step interpolation and fixed endpoints");
    require(near(roads({-81, 90}).curb, 12.8f), "unmapped apron");
    roads.assign(std::span(image).first(127), 32);
    require(roads.empty(), "truncated road upload clears the map");
    require(bay::shops({1020, 3740}, {.066f, .998f}) && !bay::shops({1020, 3740}, {1, 0}) &&
                !bay::shops({15, 1870}, {0, -1}),
            "only a wall along Valencia fronts that corridor");
    require(bay::steiner({12.2f, 1848.9f}, {-.159f, -.987f}, 6.8f) == 0 &&
                bay::steiner({18.f, 1883.8f}, {-.159f, -.987f}, 6.4f) == 5 &&
                bay::steiner({12.2f, 1848.9f}, {.159f, .987f}, 6.8f) < 0,
            "Steiner row follows actual west-facing lots");
}

void bakedFronts() {
    std::vector<uint16_t> heights(resolution * resolution, 500);
    for (int j = -4; j <= 4; ++j)
        for (int i = -4; i <= 4; ++i)
            heights[(resolution / 2 + j) * resolution + resolution / 2 + i] = uint16_t(500 + i * 4 + j * 13);
    Terrain terrain{.bay = heights};
    Street s({bayLat, bayLon});
    s.f.eye.y = 51;
    s.f.site.w = 1;
    const auto& streets = s.details.bayRoads();
    auto blank = streets({1, 2});
    require(streets.empty() && near(blank.curb, 12.8f) && blank.half == 0, "safe empty Bay street map");
    s.details.sampleBay(s.f, {}, s.out);
    require(s.out.empty(), "no Bay data loaded");
    auto draw = [&] { s.details.sampleBay(s.f, terrain, s.out); };
    // Use a positive MSL foundation and an index above the first page.
    constexpr uint32_t owner = maxVectorBuildings + 5;
    District d{};
    d.table.region[1].buildings = 1;
    d.groups.push_back({{0, 53, 9, 30}, owner, 1, 0, 0});
    d.points = {{-3.6f, 0}, {3.6f, 0}, {3.6f, 18}, {-3.6f, 18}};
    d.buildings.resize(owner + 1);
    d.buildings[owner] = {{0, 61, 9, 22}, {0, 1, 9, 3.6f}, 0, 4, 0, 1, 1, 0x01b9afa9u, 44, 51, {}};
    s.details.setBay(d);
    draw();
    require(s.out.empty(), "no invented street without a road raster");
    s.details.setBayRoads(bayRoads(), 32);
    draw();
    require(!streets.empty() && near(streets({0, -6}).curb, 0), "roads shared with street life");
    require(s.count(32) == 1 && s.count(30) >= 2 && s.count(33) == 1 && s.count(36) == 4,
            "baked siding, splayed bays, garage and stair rails");
    require(s.count(20, 1u << 31) == 1 && !s.count(19) && !s.count(23),
            "one residential entry without retail");
    auto first = s.out;
    auto entry = std::find_if(first.begin(), first.end(), [](auto& p) { return p.kind == 20; });
    const FacadePart* foot = nullptr;
    int steps = 0;
    for (auto& part : first) {
        require(part.building == owner && part.center.y > 43 && part.center.y < 63,
                "stable district ID and absolute Bay height");
        require(part.center.w > 0 && part.axes.z > 0 && part.axes.w > 0 && part.kind >= 16 && part.kind <= 48,
                "positive local dimensions");
        float depth = part.axes.z * std::abs(part.axes.y) + part.axes.w * std::abs(part.axes.x);
        require(part.center.z - depth > -5.66f, "all parts clear the measured curb");
        if (part.kind == 16 && part.axes.w < .15f && part.axes.w > .12f && part.axes.z > .78f) {
            ++steps;
            if (!foot || part.center.z < foot->center.z)
                foot = &part;
        }
        if (part.kind == 39) {
            for (unsigned side : {0u, 1u}) {
                float x = part.center.x + part.axes.z * (side ? 1.f : -1.f);
                float z = part.center.z - part.axes.w;
                float grade = float(elevation(terrain.bay, x, z, bayExtent) * .1);
                float offset = (float((part.seed >> (side * 16)) & 65535u) - 32768.f) * .001f;
                require(near(part.center.y + part.center.w + offset, grade - .034f),
                        "driveway follows the curb slope");
            }
        }
        if (part.kind == 36 && part.center.w < .05f) {
            float pitch = float(part.seed & 65535u) / 1024.f;
            float landing = part.center.y + pitch * part.axes.z;
            require(std::abs(landing - (entry->center.y - entry->center.w + .83f)) < .002f,
                    "rail slope meets the measured landing");
        }
        if (part.kind == 26 && part.axes.z > .7f && std::abs(part.center.x - entry->center.x) < part.axes.z)
            require(std::abs(part.center.y - entry->center.y) >= entry->center.w,
                    "no belt course crosses a door");
    }
    require(steps >= 3 && foot && s.count(39) == 1, "real stair treads and garage apron reach the curb side");
    float y = float(
        elevation(terrain.bay, foot->center.x + foot->axes.z, foot->center.z - foot->axes.w, bayExtent) * .1);
    require(near(foot->center.y + foot->center.w, y + .115f), "lowest tread uses its own DEM sample");
    s.f.site.x += 65;
    draw();
    s.f.site.x -= 65;
    draw();
    require(same(first, s.out), "deterministic after crossing the neighbourhood boundary");
    s.details.setBayRoads(bayRoads(23), 32);
    draw();
    require(s.out.empty(), "service lane cannot create a front door");
    auto crossing = bayRoads();
    for (int start : {12, 16})
        for (int i = 0; i < 32; i += 4) {
            auto* block = crossing.data() + start * 32 + 4 * i;
            block[0] = block[1] = 158;
            block[8] = block[9] = 45;
        }
    s.details.setBayRoads(crossing, 32);
    draw();
    require(s.out.empty(), "wall at a crossing cannot project into the carriageway");
    s.details.setBayRoads(bayRoads(), 32);
    auto& b = d.buildings[owner];
    auto split = d;
    split.points = {{-7.2f, 0}, {0, 0}, {7.2f, 0}, {7.2f, 18}, {-7.2f, 18}};
    split.buildings[owner].count = 5;
    split.buildings[owner].axes.w = 7.2f;
    s.details.setBay(split);
    draw();
    require(s.count(20) == 1, "split lot frontage has a single residential entrance");
    b.base = 53;
    s.details.setBay(d);
    draw();
    require(s.out.empty(), "raised Bay volume takes no ground entrance");
    b.base = 44;
    b.paint = 0x80b9afa9u;
    s.details.setBay(d);
    draw();
    require(s.count(23) > 0 && s.count(20, 1u << 31) == 0 && (s.count(19) || s.count(18)),
            "explicit commercial use fits one continuous shop");
    for (auto& part : s.out)
        if (part.kind == 20) {
            float grade = float(elevation(terrain.bay, part.center.x, -.24f, bayExtent) * .1);
            require(near(part.center.y - part.center.w + .18f, grade + .025f),
                    "shop threshold takes local door elevation");
        }
    auto saved = s.out;
    d = {};
    s.f.site.w = 4;
    draw();
    require(s.out.empty(), "baked path cannot draw into a streamed chart");
    s.f.eye.y = 3;
    s.add();
    s.road();
    s.draw();
    require(!s.out.empty(), "streamed pages remain usable with a baked index");
    s.f.eye.y = 51;
    s.f.site.w = 1;
    draw();
    require(same(saved, s.out), "baked index owns its data across picker and page transitions");
    s.details.setBay({});
    draw();
    require(s.out.empty(), "released Bay district has no stale attachments");

    // Recreate the six lot widths and the street east of Alamo Square in a
    // small centred crop. The flyby crosses both ends of the normal detail
    // range, so the row must stay together without duplicating any gable.
    constexpr int side = 1280;
    std::vector<uint8_t> image(side * side);
    for (int row = side - 48; row < side; row += 4) {
        auto* block = image.data() + row * side + 4 * (side / 2);
        block[0] = 173;
        block[1] = 68;
        block[8] = block[9] = 45;
        selectors(block, {0, 3, 5, 7}, true);
    }
    for (unsigned i = 0; i < 6; ++i) {
        float x = 12.2f + 1.11f * i, z = 1848.9f + 6.98f * i;
        d.points.insert(d.points.end(),
                        {{x, z + 3.21f}, {x, z - 3.21f}, {x + 18, z - 3.21f}, {x + 18, z + 3.21f}});
        d.buildings.push_back(
            {{x + 9, 62, z, 21}, {1, 0, 9, 3.21f}, 4 * i, 4, 0, 1, 11 + i, 0x01b9afa9u, 47, 50, {}});
    }
    d.table.region[1].buildings = 1;
    d.groups.push_back({{21, 56, 1866, 38}, 0, 6, 0, 0});
    s.details.setBay(d);
    s.details.setBayRoads(image, side);
    s.f.forwardTime = {1, 0, 0, 0};
    s.f.rightTan = {0, 0, 1, 1.15f};
    s.f.site.y = 1866;
    for (float x : {-237.f, -111.f, -34.f, -143.f}) {
        s.f.site.x = x;
        draw();
        require(s.count(35) == 6, "one complete row of attic gables through the flight transition");
    }
    s.f.site.x = -1400.f;
    draw();
    require(s.out.empty(), "distant terrace respects its group limit");
    s.details.setBay({});
    s.f.site.x = -153.f;
    draw();
    require(s.out.empty(), "cached terrace cannot outlive the district");
}
} // namespace

int main() {
    try {
        proportions();
        neighbours();
        localCharacter();
        shopWindows();
        pavement();
        regionalSections();
        roofDetails();
        rotationAndDensity();
        paging();
        roadDecoding();
        bakedFronts();
        std::puts("Facade layout, Bay streets, clearances, regional details and page transitions passed");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
