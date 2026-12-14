#include "airside_mesh.hpp"

namespace frog::airside {
namespace {
// Local coordinates come from the 3DEP roof returns. The international
// check-in hall is rotated 45 degrees across the two old terminals.
constexpr Vec3 international{-234., 40.6, 173.}, harvey{188., 24., 197.}, terminal2{248., 22., -282.},
    terminal3{-215., 22., -296.}, sfoTower{176., 67.36, -81.};
const Vec3 diagonal = unit({-1, 0, 1});

double crown(double x) {
    double d = std::abs(x);
    if (d < 39.2)
        return 40.5 - 3.88 * std::pow(d / 39.2, 2);
    return 39.96 - 3.36 * std::pow((d - 72.4) / 33.2, 2);
}

void canopy(Builder& b) {
    constexpr Paint washedSteel{0x06d4d6d4u, serviceWall};
    // Three shallow vaults, visible triangulated trusses at the eave,
    // and the raised central bank of skylights behind the main roof.
    b.box({0, 23.4, 3.4}, 223., 14.4, 82., {0x576866, terminalGlass});
    b.box({0, 30., 2.}, 212., 2.79, 80., rail);
    for (int wing = -1; wing <= 1; ++wing) {
        double left = wing < 0 ? -117.6 : wing > 0 ? 39.2 : -39.2;
        for (int i = 0; i < 14; i++) {
            double x = left + i * 5.6;
            auto at = [](double x, double z) { return Vec3{x, crown(x), z}; };
            Vec3 p = at(x, 55.9), q = at(x + 5.6, 55.9), r = at(x + 5.6, -5.4), s = at(x, -5.4);
            b.quad(p, q, r, s, silver);
            // The northlight is behind the truss. Without this curtain
            // the opposite side of the building shows through the roof.
            b.quad({x, 30.3, 43.1}, {x + 5.6, 30.3, 43.1}, at(x + 5.6, 43.1) - up * .57,
                   at(x, 43.1) - up * .57, tinted);
            b.quad(p - up * .76, q - up * .76, q, p, washedSteel);
            b.quad(r - up * .78, s - up * .78, s, r, aluminum);
            b.quad(s - up * .76, r - up * .76, q - up * .76, p - up * .76, {0x064e5660u, serviceWall});
            b.beam(p - up * .811, s - up * .811, .22, .261, washedSteel);
            // Open-web truss viewed from the departures road.
            for (double z : {45.1, 53.4}) {
                Vec3 a{x, 30.683, z}, c{x + 5.6, 30.683, z};
                b.beam(a, c, .347, .321, washedSteel);
                b.beam(a, at(x, z) - up * .728, .158, .158, washedSteel);
                b.beam(i % 2 ? a : c, at(x + (i % 2 ? 5.6 : 0.), z) - up * .788, .271, .252, washedSteel);
            }
            b.beam({x, 30.683, 44.9}, {x, 30.683, 53.6}, .292, .295, ivory);
        }
    }
    b.box({0, 32.72, -14.4}, 206., 3.49, 15.9, tinted);
    b.box({0, 34.79, -14.4}, 209., .83, 17.2, silver);
    for (int i = -6; i <= 6; ++i) {
        b.box({i * 14., 35.24, -14.4}, 4.51, .385, 14.1, marine);
    }
    for (double side : {-1., 1.}) {
        double x = side * 77.271;
        b.box({x, 23.117, 44.544}, 66.62, 14.94, .412, {0x06b0bab9u, serviceWall});
        for (int i = 0; i < 6; i++)
            b.box({x, 17.64 + i * 2.31, 44.887}, 66.74, .267, .313, {0x063c4147u, serviceWall});
        for (double u : {38.9, 70.5, 109.7}) {
            double p = u * side;
            b.tube({p, 11., 49.03}, {p, crown(p) - .57, 49.03}, u == 70.5 ? 1.071 : .61, ivory, 12);
            for (double j : {-1., 1.})
                b.beam({p, 30.37, 49.03}, {p + j * 4.53, crown(p + j * 4.53) - .54, 49.03}, .386, .412, zinc);
        }
    }
    b.panel({0, 23.01, 45.06}, east * 44., up * 7.73, {0xff646f69u, terminalGlass});
    // Projecting aluminum cap strips across the upper window band.
    for (int i = -11; i <= 11; ++i)
        b.box({i * 3.684, 29.17, 45.17}, .093, 2.819, .31, iron);
    for (double y : {27.644, 29.199})
        b.box({0, y, 45.153}, 88.04, .158, .314, zinc);
}

void forecourt(Builder& b) {
    b.box({0, 7.38, 5.2}, 232., 16.92, 81.5, tinted);
    b.box({0, 13.18, 57.6}, 262., 1.617, 50., pier);
    b.box({0, 14.068, 58.52}, 262., .176, 47.8, road);
    b.box({0, 14.707, 82.36}, 262., 1.296, .593, cast);
    b.box({0, 17.534, 50.956}, 227., .44, 12.72, whiteSteel);
    b.box({0, 17.343, 57.29}, 226., .189, .167, flood);
    for (int i = -8; i <= 8; ++i) {
        double x = i * 14.27;
        b.tube({x, 0, 72.1}, {x, 12.774, 72.1}, 1.169, pier, 10);
        b.box({x, 16.228, 51.23}, .267, 3.322, .267, ivory);
        if (i % 4 == 0)
            continue;
        b.box({x, 14.775, 58.61}, 4.99, 1.317, 1.906, (i % 3) ? rail : aluminum);
        b.box({x, 15.49, 58.61}, 2.92, .639, 1.753, marine);
    }
    for (int j = 0; j < 4; ++j)
        b.panel({0, 14.167, 62.6 + j * 4.127}, south * .068, east * 127., ivory);
    for (double side : {-1., 1.}) {
        Vec3 start{side * 127., 13.21, 64.731}, curve{side * 76., 13.19, 107.38};
        b.beam(start, curve, 14.17, 1.469, pierEdge);
        b.beam(curve, {side * 76., 10.88, 267.62}, 14.17, 1.527, pierEdge);
        for (int i = 0; i < 8; ++i) {
            double z = 105.82 + i * 19.5;
            b.box({side * 76., 5.6 - i * .095, z}, 2.49, 12.31 - i * .29, 3.25, pier);
        }
        b.box({side * 108., 17.46, 93.13}, 29.4, 9.09, 85.6, tinted);
        b.box({side * 108., 22.14, 93.13}, 30.2, .768, 86.2, silver);
        // Long-term and short-term arrivals structures.
        garage(b, {side * 107., 0, 249.6}, 69.7, 129.7, 9);
    }
}

void internationalTerminal(Builder& b) {
    chartOrigin(b, international);
    Basis chart(b);
    chart.at(b, international - up * international.y, diagonal);
    forecourt(b);
    canopy(b);
    for (double side : {-1., 1.}) {
        terminal(b, {side * 138.9, 0, -17.83}, 55.81, 117.2, 28.53, 1);
        terminal(b, {side * 112.6, 0, 20.77}, 31.38, 54.8, 25.31, 0);
        b.box({side * 169.2, 10., -3.79}, 10.93, 20.81, 95.7, rail);
    }
    chart.restore(b);
    terminal(b, {-519., 0, 40.46}, 391., 40.93, 19.64, 2);
    terminal(b, {-99.15, 0, 418.33}, 41.87, 381.54, 19.35, 2);
    for (double x : {-685., -616., -546., -477., -408.}) {
        b.box({x, 20.78, 40.3}, 54.72, 2.32, 16.54, marine);
        b.box({x, 22.49, 40.3}, 55.09, 1.14, 17.63, silver);
    }
    for (double z : {315., 385., 455., 525., 589.}) {
        b.box({-99., 20.731, z}, 16.31, 2.781, 54.7, tinted);
        b.box({-99., 22.514, z}, 17.84, 1.161, 55.31, silver);
    }
    constexpr Gate a[] = {{-78., 308., east, 1, narrow, 47.},    {-78., 377., east, 2, wide, 69.},
                          {-120., 344., west, 3, narrow, 46.},   {-120., 405., west, 4, vacant, 60.},
                          {-78., 453., east, 6, vacant, 69.},    {-78., 526., east, 8, wide, 70.},
                          {-120., 466., west, 9, longBody, 56.}, {-120., 531., west, 10, wide, 68.},
                          {-78., 597., east, 11, narrow, 60.},   {-120., 601., west, 12, vacant, 63.}};
    constexpr Gate g[] = {{-348., 20., north, 1, narrow, 61.},   {-416., 20., north, 2, wide, 67.},
                          {-478., 61., south, 3, longBody, 55.}, {-545., 61., south, 4, vacant, 69.},
                          {-486., 20., north, 5, vacant, 68.},   {-554., 20., north, 6, wide, 67.},
                          {-615., 61., south, 7, wide, 68.},     {-686., 61., south, 8, wide, 70.},
                          {-618., 20., north, 9, narrow, 55.},   {-686., 20., north, 10, wide, 69.}};
    stands(b, a, 'A');
    stands(b, g, 'G');
}

void hall(Builder& b, Vec3 a, Vec3 c, double w, double h, unsigned design) {
    Basis original(b);
    original.at(b, (a + c) * .5, c - a);
    terminal(b, {}, w, length(c - a) + 1., h, design);
    original.restore(b);
}

void harveyMilk(Builder& b) {
    chartOrigin(b, harvey);
    terminal(b, {57., 0, 178.3}, 188., 68., 17.89, 1);
    terminal(b, {169.6, 0, 80.71}, 58., 183., 17.42, 1);
    hall(b, {120., 0, 185.}, {174., 0, 131.}, 81.46, 20.71, 2);
    hall(b, {163., 0, 139.}, {268.74, 0, 244.74}, 79.58, 21.51, 2);
    terminal(b, {273.5, 0, 386.11}, 45.28, 312.93, 17.28, 2);
    for (double z : {295., 393., 481.}) {
        b.box({245.3, 6.39, z}, 19.81, 12.76, 25.54, tinted);
        b.box({245.3, 13.347, z}, 20.57, 1.027, 26.51, aluminum);
    }
    terminal(b, {278.51, 0, -30.4}, 168.12, 35.277, 13.58, 0);
    constexpr Gate bg[] = {{-2., 212., south, 1, regional, 37.},   {38., 212., south, 2, narrow, 40.},
                           {127., 212., south, 4, narrow, 43.},    {167., 212., south, 5, vacant, 36.},
                           {296., 263., east, 9, narrow, 41.},     {235., 299., west, 11, regional, 39.},
                           {296., 305., east, 12, regional, 42.},  {296., 349., east, 13, vacant, 42.},
                           {296., 392., east, 14, narrow, 42.},    {235., 394., west, 16, longBody, 44.},
                           {296., 434., east, 17, longBody, 40.},  {296., 475., east, 18, vacant, 40.},
                           {235., 476., west, 19, regional, 40.},  {296., 517., east, 21, narrow, 41.},
                           {271., 542., south, 23, longBody, 41.}, {251., 519., west, 26, narrow, 40.}};
    constexpr Gate c[] = {{198., 84., east, 1, vacant, 40.},     {230., -12.6, south, 2, regional, 40.},
                          {230., -48., north, 3, narrow, 41.},   {276., -12.6, south, 4, narrow, 45.},
                          {277., -48., north, 5, vacant, 45.},   {320., -12.6, south, 6, narrow, 42.},
                          {327., -48., north, 7, longBody, 46.}, {362., -31., east, 10, narrow, 42.}};
    stands(b, bg, 'B');
    stands(b, c, 'C');
}
constexpr Vec3 unitD{.7071067812, 0, -.7071067812};
void dGates(Builder& b) {
    chartOrigin(b, terminal2);
    terminal(b, {168.94, 0, -136.38}, 49.87, 175.37, 17.25, 0);
    hall(b, {102., 0, -227.}, {181., 0, -148.}, 76.69, 20.61, 1);
    hall(b, {165., 0, -202.}, {266., 0, -303.}, 43.91, 15.28, 2);
    hall(b, {242., 0, -368.}, {316., 0, -294.}, 47.853, 14.993, 2);
    terminal(b, {247., 0, -366.}, 42.12, 77.56, 14.58, 0);
    terminal(b, {303., 0, -306.}, 83.56, 39.38, 13.84, 0);
    constexpr Gate d[] = {{238., -405., north, 12, regional, 38.}, {226., -356., west, 15, narrow, 41.},
                          {345., -309., east, 7, regional, 42.},   {318., -337., unitD, 8, vacant, 40.},
                          {287., -369., unitD, 9, longBody, 44.},  {319., -286., south, 5, narrow, 40.},
                          {281., -267., south, 3, regional, 35.}};
    stands(b, d, 'D');
}

void eAndF(Builder& b) {
    chartOrigin(b, terminal3);
    terminal(b, {29.58, 0, -235.19}, 205., 53.65, 17.39, 0);
    hall(b, {-75., 0, -239.}, {-162., 0, -198.}, 70.17, 20.19, 1);
    hall(b, {-153., 0, -211.}, {-215., 0, -146.}, 61.65, 19.18, 1);
    hall(b, {-214., 0, -152.}, {-240., 0, -77.}, 53.1, 18.91, 2);
    terminal(b, {-233., 0, -47.}, 47.21, 79.16, 17.84, 0);
    hall(b, {-181., 0, -216.}, {-299., 0, -332.}, 38.93, 14.27, 1);
    terminal(b, {-433.79, 0, -325.52}, 328.58, 35.998, 14.91, 1);
    terminal(b, {-323., 0, -382.48}, 24.8, 118.44, 13.57, 0);
    terminal(b, {-30.48, 0, -341.2}, 36.42, 168.321, 14.07, 2);
    constexpr Gate e[] = {{-137., -256., north, 2, narrow, 42.}, {-95., -266., north, 3, vacant, 31.},
                          {-12., -304., east, 5, longBody, 47.}, {-49., -317., west, 6, narrow, 48.},
                          {-12., -356., east, 7, narrow, 49.},   {-49., -373., west, 8, vacant, 48.},
                          {-12., -401., east, 9, regional, 39.}, {-30., -425., north, 13, narrow, 41.}};
    constexpr Gate f[] = {{-310., -403., east, 7, narrow, 48.},    {-323., -441., north, 10, regional, 45.},
                          {-371., -343., north, 11, narrow, 54.},  {-390., -307.5, south, 12, longBody, 51.},
                          {-434., -343., north, 13, wide, 66.},    {-445., -307.5, south, 14, vacant, 52.},
                          {-501., -343., north, 15, wide, 66.},    {-500., -307.5, south, 16, narrow, 53.},
                          {-558., -307.5, south, 17, narrow, 54.}, {-598., -325., west, 21, longBody, 42.},
                          {-566., -343., north, 22, longBody, 58.}};
    stands(b, e, 'E');
    stands(b, f, 'F');
}

void garageAndTrains(Builder& b) {
    Vec3 hub{-29., 0, -29.};
    Basis chart(b);
    chart.at(b, hub);
    // Cylindrical domestic garage, open at the centre and ringed by the
    // elevated terminal loop. Keep the roof hollow over the circulation well.
    int count = 64;
    for (int i = 0; i < count; i++) {
        Vec3 p = ring(2 * pi * i / count), q = ring(2 * pi * (i + 1) / count);
        auto wall = [&](double r, double a, double h, Paint paint) {
            b.quad(p * r + up * a, q * r + up * a, q * r + up * h, p * r + up * h, paint);
        };
        wall(123.61, -.3, 10.67, garageOpen);
        wall(26., 10.67, -.3, garageOpen);
        b.triangle(up * .131, p * 26. + up * .131, q * 26. + up * .131, road);
        wall(26.298, 10.623, 11.361, pierEdge);
        if (i % 4 == 0) {
            b.box(p * 25.974 + up * 10.411, 1.31, .31, 1.21, flood);
            b.tube(p * 77.847 + up * 10.614, p * 77.847 + up * 16.81, .108, rail, 5);
            b.box(p * 77.847 + up * 16.826, .804, .181, .961, flood);
        }
        for (int j = 0; j < 4; ++j)
            wall(124.13, 3.449 * j, 3.449 * j + .937, cast);
        // Carry the chart through the trapezoids so the shader's stall
        // pitch stays aligned with the cars right around the ring.
        Vec3 pavement[] = {p * 26., p * 124., q * 124., q * 26.};
        auto& mesh = b.meshes.back();
        auto first = uint32_t(mesh.vertices.size());
        for (auto v : pavement)
            b.vertex(v + up * 10.633, up, v.x, v.z, {0x797b75, parkingDeck});
        mesh.indices.insert(mesh.indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
        b.quad(p * 146. + up * 7.35, p * 166. + up * 7.35, q * 166. + up * 7.35, q * 146. + up * 7.35, road);
        wall(166., 6.051, 8.251, pierEdge);
        wall(146., 8.251, 6.051, pier);
        if (i % 2 == 0)
            b.tube(p * 155.21, p * 155.21 + up * 7.4, 1.16, pier, 6);
        if (i % 4 == 2) {
            b.tube(p * 117.5 + up * 10.63, p * 117.5 + up * 17., .103, iron, 5);
            b.box(p * 117.5 + up * 17.024, .763, .179, .453, flood);
        }
        if (i % 8 == 0) {
            b.box(p * 91.31 + up * 14.12, 9.236, 12.671, 9.236, tinted);
            b.box(p * 91.31 + up * 20.751, 10.27, 1.02, 10.27, ivory);
        }
    }
    for (int j = 0; j < 8; ++j) {
        double r = 36. + 11. * j;
        int n = int(std::round(2. * pi * r / 2.91));
        for (int i = 0; i < n; ++i) {
            unsigned seed = uint32_t(i + 391 * j) * 0x9e3779b9u;
            seed ^= seed >> 16u;
            if (seed % 17u < 5u)
                continue;
            double angle = 2. * pi * i / n;
            double arc = r * std::abs(std::remainder(angle, pi * .25));
            if ((j == 5 && arc < 8.7) || (j == 4 && arc < 4.5))
                continue;
            auto p = ring(angle);
            constexpr Paint cars[] = {whiteSteel, ink, iron, aluminum, marine, whiteSteel, rail, {0x624944}};
            double shift = .051 * (int((seed >> 6u) & 7u) - 3);
            b.beam(p * (r - 2.11 + shift) + up * 11.053, p * (r + 2.11 + shift) + up * 11.053, 1.94, .819,
                   cars[seed % 8u]);
            b.beam(p * (r - 1.38 + shift) + up * 11.666, p * (r + 1.38 + shift) + up * 11.666, 1.816, .473,
                   marine);
            b.panel(p * (r + shift) + up * 11.91, p * .964, cross(up, p) * .843, cars[seed % 8u]);
        }
    }
    constexpr Vec3 loop[] = {{-304., 15.6, 76.}, {-85., 16.2, -125.}, {-53., 16.2, -139.}, {56., 16.2, -139.},
                             {91., 16.2, -124.}, {124., 16.2, -91.},  {139., 16.2, -56.},  {139., 16.2, 54.},
                             {120., 16.2, 85.},  {-74., 16.2, 294.}};
    for (size_t i = 1; i < std::size(loop); ++i) {
        Vec3 a = loop[i - 1], c = loop[i], dir = unit(c - a);
        b.beam(a - dir, c + dir, 8.384, 2.17, pier);
        auto tangent = unit(cross(up, dir));
        for (double side : {-1., 1.}) {
            Vec3 offset = tangent * (side * 4.19) + up * 1.03;
            b.beam(a + offset - dir, c + offset + dir, .61, 1.309, pierEdge);
        }
        int n = std::max(1, int(length(a - c) / 16.93));
        for (int j = 0; j < n; ++j) {
            Vec3 p = a + (c - a) * ((j + .5) / n);
            b.tube({p.x, 0, p.z}, p, 1.053, pier, 8);
        }
        if (length(c - a) < 61.)
            continue;
        b.beam(a * .5 + c * .5 - dir * 19.6 + up * 3.451, a * .5 + c * .5 + dir * 19.6 + up * 3.451, 13.136,
               5.051, tinted);
        b.beam(a * .5 + c * .5 - dir * 21.2 + up * 6.12, a * .5 + c * .5 + dir * 21.2 + up * 6.12, 13.949,
               .461, aluminum);
    }
    chart.restore(b);
}

void controlTower(Builder& b) {
    chartOrigin(b, sfoTower);
    garageAndTrains(b);
    Basis chart(b);
    chart.at(b, sfoTower - up * sfoTower.y);
    // Profile of the 221-foot tower from the connector between T1 and T2.
    struct Section {
        double y, r;
    };
    constexpr Section contour[] = {{12.6, 5.88},  {28.4, 5.56}, {35.4, 6.27},
                                   {42.69, 7.44}, {50.12, 9.4}, {58.33, 12.66}};
    for (size_t j = 1; j < std::size(contour); ++j) {
        auto [a, r] = contour[j - 1];
        auto [h, s] = contour[j];
        for (int i = 0; i < 40; ++i) {
            double angle = 2 * pi * i / 40;
            Vec3 p = ring(angle), q = ring(angle + 2 * pi / 40.);
            b.quad(p * r + up * a, q * r + up * a, q * s + up * h, p * s + up * h, shaft);
        }
        double t = 2.2 + 1.99 * std::pow((h - 12.6) / 45.73, 2.);
        Vec3 p = ring(-2.541), q = ring(-2.541 - .41), u = ring(-2.541 + .41);
        b.quad(q * (r + .09) + up * a, u * (r + .09) + up * a, u * (s + .09) + up * h, q * (s + .09) + up * h,
               marine);
        b.quad(p * (r + .18) + up * a + ring(-2.541 - pi / 2., t * .53),
               p * (r + .18) + up * a - ring(-2.541 - pi / 2., t * .53),
               p * (s + .18) + up * h - ring(-2.541 - pi / 2., t * .54),
               p * (s + .18) + up * h + ring(-2.541 - pi / 2., t * .54), {0x2d7fbc, lamp});
    }
    for (int i = 0; i < 19; ++i) {
        double a = 2 * pi * i / 19.;
        if (a > 3.1 && a < 4.32)
            continue;
        b.quad(ring(a, 9.09) + up * 48.72, ring(a + .086, 9.09) + up * 48.72,
               ring(a + .267, 11.83) + up * 55.86, ring(a + .195, 11.83) + up * 55.86, {0x373b39, glass});
    }
    halo(b, up * 58.32, 12.66, 12.779, .56, 36, aluminum);
    halo(b, up * 58.87, 8.74, 7.09, 1.227, 24, ink);
    halo(b, up * 60.08, 6.94, 8.12, 3.986, 24, {0x152c3a, glass});
    halo(b, up * 64.04, 8.12, 8.614, 2.7, 24, rail);
    halo(b, up * 66.71, 8.761, 8.89, .652, 24, aluminum);
    for (int i = 0; i < 12; ++i) {
        Vec3 p = ring(2 * pi * i / 12);
        b.beam(p * 6.99 + up * 60.057, p * 8.19 + up * 64.12, .117, .158, ink);
        b.tube(p * 7.5 + up * 67.31, p * 7.5 + up * (69.3 + i % 3), .058, iron, 5);
        if (i % 4 == 0)
            b.box(p * 7.7 + up * 67.81, .269, .29, .269, redLight);
    }
}
} // namespace

std::span<const Group> sanFrancisco() {
    static constexpr Group landmarks[] = {
        {international, 495., 467., internationalTerminal, "SFO International Terminal"},
        {harvey, 241., 418., harveyMilk, "SFO Harvey Milk Terminal"},
        {terminal2, 181., 241., dGates, "SFO Terminal 2"},
        {terminal3, 450., 296., eAndF, "SFO Terminal 3"},
        {sfoTower, 517., 355., controlTower, "SFO Control Tower"}};
    return landmarks;
}
} // namespace frog::airside
