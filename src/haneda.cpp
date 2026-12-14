#include "airside_mesh.hpp"

namespace frog::airside {
namespace {
// PLATEAU's roof heights delineate the original terminal cores. The
// north satellite and connector follow the newer surveyed gate lines.
constexpr Vec3 t1{153., 39., 103.}, t2{641., 34., 83.}, t3{-1231., 42., -225.}, tower{305., 115.7, -174.};
constexpr Paint porcelainRoof{0xd7dcdb, terminalRoof}, blueGlass{0x233640, terminalGlass},
    bronze{0x96938c, steel};

void gallery(Builder& b, Vec3 p, double d, double h) {
    // Outboard observation terrace with a continuous wind screen and
    // a row of roof lanterns above the head of the airside glazing.
    b.box(p + up * h, 16., .671, d, cast);
    for (double j : {-1., 1.}) {
        b.box(p + up * (h + 1.254) + east * (j * 7.93), .136, 1.84, d, marine);
        b.box(p + up * (h + 2.197) + east * (j * 7.93), .267, .17, d, aluminum);
    }
    int n = std::max(1, int(d / 11.));
    for (int i = 0; i < n; ++i) {
        auto offset = p + south * ((double(i) / n - .5) * d);
        b.box(offset + up * (h + 1.218) + east * 7.89, .27, 2.56, .31, zinc);
        if (i % 4 == 0)
            b.box(offset + up * (h + 2.31) + east * 7.89, .281, .167, .262, flood);
    }
}

void terminalOne(Builder& b) {
    chartOrigin(b, t1);
    terminal(b, {156.53, 0, 96.31}, 82.7, 509.23, 23.74, 1);
    terminal(b, {135.15, 0, -218.89}, 40.636, 135.524, 11.73, 0);
    terminal(b, {135.15, 0, 414.12}, 40.643, 131.558, 12.28, 0);
    terminal(b, {128., 0, -293.}, 154., 34., 12.277, 1);
    terminal(b, {128., 0, 495.5}, 154., 40.83, 15.02, 1);
    terminal(b, {85.23, 0, 99.87}, 68.93, 106.79, 11.782, 0);
    // Long red arch of the observation deck, with stepped levels above
    // the central departures hall and the lower, westward observation wing.
    b.box({163.28, 25.37, 94.25}, 55., 3.37, 479.8, tar);
    for (double z : {-49., 249.}) {
        b.box({143.2, 27.79, z}, 22.9, 3.68, 171.6, blueGlass);
        b.box({143.2, 29.89, z}, 23.91, .72, 172.2, aluminum);
        gallery(b, {123.11, 0, z}, 166.78, 24.04);
    }
    b.box({146.28, 28.59, 104.24}, 56.81, 8.897, 109.1, blueGlass);
    b.box({146.28, 33.28, 104.24}, 58.09, 1.086, 110.87, ivory);
    b.box({162.28, 34.17, 104.24}, 36.68, 5.78, 62.12, tinted);
    b.box({162.28, 37.23, 104.24}, 37.86, .78, 63.2, silver);
    for (int i = 0; i < 16; ++i) {
        auto arch = [](double theta, double x) {
            return Vec3{x, 34.97 + 5.637 * std::sin(theta), 104.14 + 27.126 * std::cos(theta)};
        };
        double a = i * pi / 16., c = (i + 1) * pi / 16.;
        b.quad(arch(a, 139.), arch(a, 181.), arch(c, 181.), arch(c, 139.), {0x9f5144, terminalRoof});
        b.beam(arch(a, 138.97), arch(c, 138.97), .73, .849, vermilion);
    }
    gallery(b, {107.04, 0, 101.73}, 82., 12.07);
    // The north satellite has six fixed bridges from a slender concourse.
    terminal(b, {148.84, 0, -679.83}, 22.5, 330.51, 13.8, 1);
    walkway(b, {151., 7.78, -840.}, {151., 7.78, -898.}, 4.57);
    walkway(b, {151., 7.78, -898.}, {125., 7.78, -908.}, 4.57);
    walkway(b, {155., 8.11, -301.}, {162., 8.11, -517.}, 5.73);
    constexpr Gate a[] = {{200., 516., south, 1, narrow, 45.},   {150., 516., south, 2, longBody, 51.},
                          {94., 516., south, 3, vacant, 54.},    {42., 516., south, 4, narrow, 44.},
                          {51., 489., west, 6, regional, 39.},   {115., 407., west, 8, narrow, 62.},
                          {115., 322., west, 9, wide, 74.},      {115., 232., west, 10, wide, 79.},
                          {51., 147., west, 11, narrow, 40.},    {51., 106., west, 12, vacant, 40.},
                          {51., 65., west, 13, narrow, 40.},     {115., -70., west, 15, wide, 77.},
                          {115., -149., west, 16, wide, 75.},    {115., -235., west, 17, narrow, 48.},
                          {51., -292., west, 18, longBody, 56.}, {72., -310., north, 21, narrow, 40.},
                          {116., -310., north, 22, vacant, 44.}, {188., -310., north, 23, narrow, 45.},
                          {137., -531., west, 24, narrow, 65.},  {137., -621., west, 25, wide, 73.},
                          {137., -697., west, 26, vacant, 72.},  {137., -767., west, 27, longBody, 65.},
                          {137., -836., west, 28, narrow, 63.},  {123., -906., west, 29, vacant, 64.}};
    stands(b, a, 0);
}

// Repeating folded canopies over the international departure hall.
// Terminal 2 international extension. The membrane spans between six
// pairs of steel diagonals. Dark gutters and the glazed gables cut
// through the white roof, above an undulating entrance canopy.
void diamonds(Builder& b) {
    constexpr double width = 21.253;
    constexpr Paint skin{0xf3eee0, terminalRoof}, frame{0xe5e3da, steel}, band{0x66898f, glass};
    constexpr double sample[] = {0., .061, .156, .305, .5, .695, .844, .939, 1.};
    for (int i = 0; i < 6; ++i) {
        double z = 301. + i * width;
        auto shell = [&](double x, double t) {
            double slope = std::abs(2. * t - 1.);
            double crest = 33.11 - 4.13 * std::pow((x - 624.) / 43., 2.);
            double arch = 3.02 - 4.13 * std::pow(slope, 1.83);
            return Vec3{x, crest + arch, z + t * width};
        };
        auto gable = [&](double t) {
            double crown = 1. - std::abs(2. * t - 1.);
            return Vec3{586.89, 24.518 + crown * 8.14, z + t * width};
        };
        for (int j = 0; j < 8; ++j) {
            double u = sample[j], v = sample[j + 1];
            Paint color = j == 0 || j == 7 ? marine : skin;
            for (int k = 0; k < 8; ++k) {
                double x = 595.4 + k * 9.73;
                Vec3 p = shell(x, u), q = shell(x, v), r = shell(x + 9.73, v), s = shell(x + 9.73, u);
                b.quad(p, q, r, s, color);
                if (j == 1 || j == 7)
                    b.beam(p, s, .249, .243, frame);
            }
            auto a = gable(u), c = gable(v), p = shell(595.4, u), q = shell(595.4, v);
            b.quad(a, c, q, p, color);
            b.beam(a, p, .167, .179, frame);
            b.beam(a, c, .793, .791, frame);
            b.quad({587.47, 23.44, a.z}, {587.47, 23.44, c.z}, c + east * .58, a + east * .58, blueGlass);
            for (double x : {595.4, 605.13, 624.59, 644.05, 663.51})
                b.beam(shell(x, u), shell(x, v), .213, .179, frame);
        }
        for (int j = 0; j < 4; j++) {
            double y = 25.092 + j * 1.76;
            b.box({587.118, y, z + width * .5}, .83, .762, (32.658 - y) * width / 8.14, frame);
        }
        b.box({587.61, 19.537, z + width * .5}, 1.061, 9.462, width, ivory);
        for (double y : {17.84, 21.92}) {
            b.box({587.042, y, z + width * .5}, .161, .876, width, band);
            b.box({586.941, y + .56, z + width * .5}, .182, .169, width, aluminum);
        }
        b.box({586.884, 23.865, z + width * .5}, 1.02, .647, width, frame);
        for (double t : {0., 1.}) {
            Vec3 crown{586.31, 24.31, z + width * .5}, foot{586.31, 15.228, z + width * t};
            b.beam(crown, foot, 1.375, 1.312, frame);
        }
        auto awning = [&](double t) {
            return Vec3{580.46, 14.79 + .521 * std::cos(4. * pi * t), z + t * width};
        };
        for (int j = 0; j < 12; j++) {
            auto a = awning(j / 12.), c = awning((j + 1) / 12.);
            b.quad(a, c, c + east * 8., a + east * 8., silver);
            b.beam(a, c, .243, .316, aluminum);
            b.beam(a, a + east * 8., .089, .11, zinc);
        }
        b.box({580.982, 14.047, z + width * .5}, .211, .099, width - .51, flood);
        b.box({585.63, 6.92, z}, .499, 13.87, .499, ivory);
    }
}

void terminalTwo(Builder& b) {
    chartOrigin(b, t2);
    terminal(b, {636.76, 0, 73.52}, 84.58, 710.76, 14.92, 2);
    terminal(b, {632.26, 0, 92.15}, 64.67, 646.11, 23.69, 0);
    b.box({611., 26., .93}, 19.289, 4.17, 594., blueGlass);
    b.box({610.8, 28.691, .93}, 20.26, 1.684, 597., porcelainRoof);
    // Swept skylight and the observation terraces above the floor band.
    for (int i = 0; i < 9; ++i) {
        auto arch = [](int j, double z) {
            double t = double(j) / 9.;
            return Vec3{611. + 39. * t, 26.14 + 4.36 * std::sin(pi * t), z};
        };
        auto p = arch(i, 301.), q = arch(i + 1, 301.), r = arch(i + 1, -203.), s = arch(i, -203.);
        b.quad(p, q, r, s, i % 5 == 0 ? marine : silver);
        b.beam(p, s, .282, .26, zinc);
    }
    gallery(b, {655.79, 0, 72.}, 430., 24.03);
    b.box({639., 26.72, 95.}, 78., 4.81, 65., blueGlass);
    b.box({639., 29.43, 95.}, 81., .88, 66.3, aluminum);
    b.box({630., 30., 95.}, 62., 2.167, 27., silver);
    b.box({630.21, 20.4, 365.17}, 84.97, 11.91, 127.4, blueGlass);
    diamonds(b);
    terminal(b, {785., 0, -314.6}, 178., 31.49, 12.613, 2);
    terminal(b, {630.2, 0, -264.57}, 65.979, 59.37, 21.934, 2);
    Basis chart(b);
    chart.at(b, {676.77, 0, -280.09}, unit({-1., 0, 1.}));
    terminal(b, {}, 30.01, 90.71, 14.56, 0);
    chart.restore(b);
    terminal(b, {748.56, 0, 493.08}, 298.83, 38.3, 14.73, 2);
    terminal(b, {647., 0, 449.9}, 78.97, 64.81, 21.29, 2);
    // Northern satellite and 2025 covered connection.
    terminal(b, {641., 0, -745.}, 23.62, 166.47, 16.69, 2);
    terminal(b, {664.03, 0, -495.}, 23.28, 164.54, 16.17, 2);
    walkway(b, {641., 8.29, -664.}, {664., 8.29, -576.}, 8.61);
    walkway(b, {664., 8.29, -416.}, {641., 8.29, -289.}, 9.81);
    constexpr Gate a[] = {{653., -822., east, 47, narrow, 67.},  {653., -753., east, 48, vacant, 67.},
                          {653., -681., east, 49, wide, 69.},    {676., -576., east, 50, narrow, 71.},
                          {676., -491., east, 51, wide, 69.},    {676., -426., east, 52, narrow, 59.},
                          {806., -330., north, 53, wide, 66.},   {871., -330., north, 54, narrow, 54.},
                          {874., -315., east, 55, vacant, 30.},  {874., -299., south, 56, wide, 67.},
                          {806., -299., south, 57, vacant, 67.}, {679., -210., east, 58, wide, 77.},
                          {679., -90., east, 59, narrow, 69.},   {679., -18., east, 60, wide, 70.},
                          {679., 55., east, 61, wide, 70.},      {679., 126., east, 62, vacant, 68.},
                          {679., 195., east, 63, wide, 68.},     {679., 260., east, 64, longBody, 60.},
                          {679., 330., east, 65, wide, 72.},     {766., 474., north, 66, narrow, 69.},
                          {866., 474., north, 67, wide, 77.},    {898., 493., east, 68, narrow, 38.},
                          {878., 512., south, 69, narrow, 55.},  {817., 512., south, 70, wide, 65.},
                          {757., 512., south, 71, narrow, 54.},  {693., 512., south, 72, wide, 68.},
                          {626., 512., south, 73, vacant, 64.}};
    stands(b, a, 0);
}

void terminalThree(Builder& b) {
    chartOrigin(b, t3);
    terminal(b, {-1087., 0, -575.61}, 502., 31.21, 18.74, 2);
    terminal(b, {-884., 0, -536.54}, 88., 62.41, 17.98, 0);
    terminal(b, {-1192., 0, -292.31}, 52., 569.19, 18.534, 0);
    terminal(b, {-1185., 0, 39.56}, 37., 122.37, 18.473, 2);
    terminal(b, {-1204., 0, 154.29}, 27.21, 129.72, 18.774, 0);
    terminal(b, {-1227., 0, 92.41}, 30.18, 62.85, 21.67, 0);
    walkway(b, {-1204., 8.37, 210.}, {-1204., 8.37, 270.}, 5.37);
    walkway(b, {-1204., 8.37, 270.}, {-1169., 8.37, 270.}, 5.09);
    terminal(b, {-1227.84, 0, -435.52}, 15.98, 146.05, 28.12, 2);
    terminal(b, {-1256.84, 0, -227.81}, 110.24, 266.1, 24.616, 0);
    terminal(b, {-1226.37, 0, -74.04}, 32.19, 49.54, 27.81, 1);
    b.box({-1233., 28.12, -227.57}, 76., 5.923, 261.41, tinted);
    // The asymmetric vault rises toward the airfield. A second, shallow
    // skirt shelters the observation deck and blind service bays.
    constexpr Vec3 section[] = {{-1318., 26.23, 0}, {-1283., 27.39, 0}, {-1262., 29.33, 0},
                                {-1244., 33.52, 0}, {-1231., 38.24, 0}, {-1220., 41.86, 0}};
    for (size_t i = 1; i < std::size(section); ++i) {
        auto a = section[i - 1], c = section[i];
        b.quad(a + north * 94., c + north * 94., c + north * 361., a + north * 361., silver);
        b.quad(a + north * 94. - up * 2.03, c + north * 94. - up * 2.03, c + north * 94., a + north * 94.,
               rail);
        b.quad(c + north * 361. - up * 2.03, a + north * 361. - up * 2.03, a + north * 361., c + north * 361.,
               rail);
        for (int end : {94, 361}) {
            b.quad(a + north * end, c + north * end, {c.x, 24., -double(end)}, {a.x, 24., -double(end)},
                   blueGlass);
        }
    }
    b.box({-1220.56, 35.62, -227.5}, 1.45, 12.679, 266.18, blueGlass);
    b.box({-1189.76, 25.37, -221.52}, 38.82, 6.624, 234.16, tinted);
    b.box({-1189.77, 29.17, -221.52}, 40.61, 1.13, 237.19, rail);
    gallery(b, {-1199., 0, -222.45}, 214.75, 29.6);
    for (int k = 0; k < 41; ++k) {
        double z = -357.48 + k * 6.5;
        b.beam({-1220., 32.43, z}, {-1218.61, 41.93, z}, .647, .317, aluminum);
        b.beam({-1244., 33.74, z}, {-1218.58, 41.79, z}, .432, .478, ivory);
    }
    garage(b, {-1432.66, 0, -97.34}, 81.23, 156.27, 8);
    terminal(b, {-1334.36, 0, -211.97}, 23.87, 192.12, 18.47, 1);
    walkway(b, {-1434., 14.82, -143.}, {-1303., 14.82, -143.}, 6.369);
    constexpr Gate a[] = {{-1169., 270., east, 105, narrow, 64.},   {-1190., 194., east, 106, wide, 74.},
                          {-1166., 103., east, 107, wide, 75.},     {-1166., 16., east, 108, wide, 73.},
                          {-1166., -58., east, 109, vacant, 73.},   {-1166., -132., east, 110, wide, 72.},
                          {-1166., -202., east, 111, wide, 67.},    {-1166., -288., east, 112, narrow, 72.},
                          {-1166., -360., east, 113, vacant, 71.},  {-1166., -432., east, 114, wide, 71.},
                          {-919., -506., south, 140, narrow, 58.},  {-859., -506., south, 141, regional, 54.},
                          {-829., -591., north, 142, wide, 68.},    {-896., -591., north, 143, longBody, 63.},
                          {-970., -591., north, 144, vacant, 72.},  {-1045., -591., north, 145, wide, 74.},
                          {-1121., -591., north, 146, wide, 74.},   {-1205., -591., north, 147, narrow, 68.},
                          {-1276., -591., north, 148, vacant, 68.}, {-1338., -591., north, 149, narrow, 54.}};
    stands(b, a, 0);
}

void legacyTower(Builder& b) {
    Basis chart(b);
    chart.at(b, {281., 0, -402.});
    // Older control room above two rounded supporting piers and the
    // stacked, bronze-banded operations centre. The crown is a radome.
    for (double side : {-1., 1.}) {
        halo(b, {side * 8.23, -1., 0}, 3.88, 3.88, 66.46, 16, cast);
        b.box({side * 3.961, 14.21, 0}, 6.43, 28.60, 11.762, bronze);
    }
    for (int i = 0; i < 3; ++i) {
        halo(b, up * (53.63 + 4.61 * i), 7.269, 7.379, 3.511, 20, bronze);
        halo(b, up * (57.059 + 4.61 * i), 7.402, 7.402, 1.228, 20, marine);
    }
    halo(b, up * 67.34, 7.891, 8.319, 3.586, 24, cast);
    halo(b, up * 70.862, 7.062, 8.251, 3.281, 24, marine);
    halo(b, up * 74.05, 8.413, 8.881, 2.242, 24, bronze);
    for (int i = 0; i < 5; i++) {
        double a = i * pi / 10., c = (i + 1) * pi / 10.;
        halo(b, up * (76.216 + 3.95 * std::sin(a)), 3.619 * std::cos(a), std::max(.047, 3.619 * std::cos(c)),
             3.95 * (std::sin(c) - std::sin(a)), 16, ivory);
    }
    b.box({0, 80.338, 0}, .223, .224, .213, redLight);
    for (double z : {43., 22., -32., -51., -70.}) {
        double x = z > 0. ? -10.13 : -9.75;
        double h = z > 0 ? 38.17 : 25.34;
        b.box({x, h * .5 - .46, z}, 39., h + .8, 18.43, bronze);
        for (double side : {-1., 1.})
            halo(b, {x + 14.92 * side, -.57, z}, 5.67, 5.67, h + .51, 16, bronze);
        for (int j = 0; j < int(h / 5.); ++j)
            b.box({x, j * 5. + 3.622, z}, 39.216, 1.71, 18.64, tinted);
        b.box({x, h, z}, 39.86, .72, 19.63, silver);
    }
    chart.restore(b);
}

// Landside roads are structures here. The surveyed expressway stays at
// ground level and passes beneath the two independent cable-stayed decks.
void deck(Builder& b, Vec3 a, Vec3 c, double width, bool lights = true, bool piers = true) {
    Vec3 along = unit(c - a), across = unit(cross(up, along));
    double distance = length(c - a);
    b.beam(a - up * .639, c - up * .639, width, 1.233, road);
    for (double side : {-1., 1.}) {
        auto kerb = across * ((width * .5 - .13) * side);
        b.beam(a + kerb - up * .348, c + kerb - up * .348, .46, 1.914, pierEdge);
        b.beam(a + kerb + up * .947, c + kerb + up * .947, .149, .156, zinc);
        b.beam(a + kerb * .89, c + kerb * .89, .12, .067, ivory);
    }
    int n = std::max(1, int(distance / 9.5));
    for (int j = 0; j < n; ++j) {
        auto lane = a + (c - a) * ((j + .5) / n);
        b.panel(lane + up * .019, along * 1.823, across * .069, ivory);
        if (lights && j % 4 == 1) {
            Vec3 base = lane + across * (width * .5 - .17), pole = base + up * 7.3;
            b.tube(base, pole, .107, zinc, 5);
            b.beam(pole, pole - across * 1.83 + up * .373, .164, .18, aluminum);
            b.box(pole - across * 1.636 + up * .257, .599, .139, .451, flood);
        }
        if (piers && (j % 3 == 0 && (lane.x < 336. || lane.x > 454.)) && lane.y > 3.8)
            b.box({lane.x, (lane.y - 1.) * .5, lane.z}, 1.735, lane.y - 1., width * .33, pierEdge);
    }
}
void skyArch(Builder& b) {
    // Haneda Sky Arch. The twin 103.4 m links are 90 m apart. Their
    // stays meet one arch, spanning 160 m across the terminal loop.
    Basis chart(b);
    chart.at(b, {396.5, 0, 107.});
    auto arc = [](double z) {
        double t = z / 80.;
        return Vec3{-24. + .023 * z, 40.26 - 40.26 * t * t, z};
    };
    Paint red{0x05ae4230, serviceWall};
    for (int i = 0; i < 40; ++i) {
        double z = i * 4. - 80.;
        auto edge = [&](double t, double sign) {
            auto v = unit(up + south * (t * .01258));
            return arc(t) + v * (sign * (1.56 + std::abs(t) * .0139));
        };
        auto a = edge(z, -1.), c = edge(z, 1.), p = edge(z + 4., -1.), q = edge(z + 4., 1.);
        Vec3 u = east * 1.67;
        b.quad(a + u, c + u, q + u, p + u, red);
        b.quad(c - u, a - u, p - u, q - u, red);
        b.quad(c + u, c - u, q - u, q + u, red);
        b.quad(a - u, a + u, p + u, p - u, red);
    }
    b.box(arc(0.) + up * 1.757, .36, .225, .38, redLight);
    for (double side : {-1., 1.}) {
        double z = side * 45.;
        deck(b, {-51.7, 5.42, z}, {51.7, 5.42, z}, 13.25, true, false);
        for (double j : {-1., 1.}) {
            auto p = Vec3{51.7 * j, 5.42, z};
            b.box(p - up * 3.08, 3.29, 5.85, 13.25, cast);
            deck(b, p, {95. * j, .15, z}, 10.14, false);
        }
        for (int j = 0; j < 8; ++j) {
            double u = 16.4 + j * 6.21;
            Vec3 end{-3., 5.873, z};
            Vec3 start = arc(u * side);
            start.x += 1.59;
            b.tube(end, start, .119, rail, 6);
        }
        b.box({-3., 5.761, z}, 4.44, 1.628, 3.12, cast);
        b.box(arc(79. * side) + up * .413, 5.73, 4.69, 6.12, pierEdge);
    }
    chart.restore(b);
}
// The northbound and southbound roads bend apart below the access
// bridges. Follow their two medians so the carriageways stay clear.
void approach(Builder& b) {
    constexpr Vec3 inner[] = {{365., 0, -932.}, {376., 0, -859.}, {385., 0, -803.},
                              {393., 0, -722.}, {395., 0, -649.}, {395., 0, -493.}};
    constexpr Vec3 outer[] = {{407., 0, -932.}, {424., 0, -848.}, {433., 0, -791.},
                              {440., 0, -729.}, {444., 0, -663.}, {445., 0, -604.}};
    for (auto path : {std::span(inner), std::span(outer)}) {
        for (size_t i = 1; i < path.size(); ++i) {
            auto a = path[i - 1], c = path[i];
            b.beam(a + up * .413, c + up * .413, .627, .846, cast);
            b.beam(a + up * .994, c + up * .994, .263, .176, zinc);
            int count = std::max(2, int(std::ceil(length(a - c) / 36.)));
            for (int j = 0; j < count; ++j) {
                Vec3 foot = a + (c - a) * (double(j) / count);
                if (foot.z < -859. || std::abs(foot.z + 600.) < 14. || std::abs(foot.z + 555.) < 11.)
                    continue;
                Vec3 top = foot + up * 10.693;
                b.tube(foot, top, .108, aluminum, 6);
                for (double sign : {-1., 1.}) {
                    Vec3 arm = top + east * (1.897 * sign) + up * .381;
                    b.beam(top - up * .43, arm, .114, .129, ivory);
                    b.box(arm, .771, .217, .316, flood);
                }
            }
        }
    }
    for (auto p : {Vec3{385., 0, -750.}, Vec3{427., 0, -799.}}) {
        b.tube(p, p + up * 7.271, .136, zinc, 6);
        b.beam(p + up * 6.871, p + up * 6.871 + west * 7.4, .312, .337, zinc);
        for (unsigned j = 0; j < 2; ++j) {
            Vec3 center = p + up * 6.883 + west * (2.06 + j * 3.51);
            b.box(center, 3.452, 1.96, .284, rail);
            b.panel(center + north * .151, west * 1.66, up * .91,
                    {(2u - j) << 24 | uint32_t('T') << 16, terminalGlass});
        }
    }
}

void accessRoads(Builder& b) {
    skyArch(b);
    approach(b);
    // The spans at the north end run side by side. Their paired pylons
    // stand over the carriageways and are visible between the towers.
    for (int i = 0; i < 2; ++i) {
        double z = i ? -555. : -600., h = i ? 37.4 : 41.36, w = i ? 12.57 : 18.64;
        double start = i ? 298.5 : 205., stop = i ? 465.5 : 503., y = i ? 6.54 : 7.57;
        Vec3 a{start, y, z}, c{stop, y, z};
        deck(b, a, c, w);
        deck(b, {start - 41., .166, z}, a, w, false);
        deck(b, c, {stop + 46., .173, z}, w, false);
        for (double side : {-1., 1.}) {
            Vec3 p{382., 0, z + side * (w * .5 - .39)};
            b.taper(p, p + up * h, 2.76, 2.314, 2.371, 2.106, aluminum);
            b.box(p + up * (h + .185), .259, .346, .27, redLight);
            for (int n = 0; n < 3; ++n)
                for (double j : {-1., 1.}) {
                    Vec3 top = p + up * (h - 2.126 - n * 3.398);
                    Vec3 end = p + east * (j * (68.12 - 14.93 * n)) + up * (y + .91);
                    b.tube(top, end, .114, rail, 6);
                    b.box(end, 1.62, .811, .741, iron);
                }
        }
    }
    deck(b, {222., 7.18, -258.}, {303., 7.42, -269.}, 13.76);
    deck(b, {303., 7.42, -269.}, {471., 7.47, -268.}, 13.76);
    deck(b, {471., 7.47, -268.}, {537., .37, -252.}, 13.76);
    deck(b, {222., 7.18, -258.}, {212., .26, -192.}, 13.76);
    deck(b, {205., .256, 413.}, {233., 6.51, 465.}, 13.41);
    deck(b, {233., 6.51, 465.}, {278., 6.53, 479.}, 13.41);
    deck(b, {278., 6.53, 479.}, {425., 6.53, 479.}, 13.41);
    deck(b, {425., 6.53, 479.}, {517., .24, 471.}, 13.41);
}

void towers(Builder& b) {
    chartOrigin(b, tower);
    garage(b, {280., 0, -48.}, 65., 212., 6);
    garage(b, {278., 0, 257.}, 66., 183., 6);
    garage(b, {506., 0, -54.}, 61.37, 206., 7);
    garage(b, {509., 0, 239.}, 61., 157., 8);
    garage(b, {511., 0, 373.}, 49.4, 86.5, 6);
    terminal(b, {512., 0, -506.}, 51.81, 42.64, 22.97, 1);
    terminal(b, {515., 0, -451.}, 39.83, 27.68, 25.92, 0);
    for (double z : {-35., 250.}) {
        walkway(b, {197., 9.878, z}, {249., 9.878, z}, 5.88);
        walkway(b, {535., 9.878, z}, {601., 9.878, z}, 5.88);
    }
    legacyTower(b);
    accessRoads(b);
    Basis chart(b);
    chart.at(b, tower - up * tower.y);
    b.tube(up * (-1.), up * 90.67, 8.084, shaft, 40, true);
    for (int i = 0; i < 32; ++i) {
        auto p = ring(2 * pi * i / 32., 8.086);
        b.tube(p, p + up * 90.71, .079, iron, 4);
    }
    halo(b, up * 89.71, 8.084, 12.525, 2.861, 32, ivory);
    for (int i = 0; i < 3; ++i) {
        auto y = 92.52 + i * 3.831;
        halo(b, up * y, 12.52, 12.639, 2.801, 32, ivory);
        halo(b, up * (y + 2.739), 12.289, 12.321, 1.184, 32, marine);
    }
    halo(b, up * 103.944, 12.71, 12.811, .547, 32, aluminum);
    halo(b, up * 104.47, 9.871, 8.897, 1.893, 24, rail);
    halo(b, up * 106.31, 8.126, 9.341, 4.266, 24, {0x213744, glass});
    halo(b, up * 110.53, 9.614, 9.726, 1.492, 24, ivory);
    halo(b, up * 111.99, 9.927, 3.341, 1.021, 24, zinc);
    for (int i = 0; i < 24; ++i) {
        Vec3 p = ring(2 * pi * i / 24);
        b.beam(p * 8.14 + up * 106.33, p * 9.47 + up * 110.64, .151, .183, iron);
        if (i % 6 == 0)
            b.box(p * 12.52 + up * 104.75, .275, .277, .278, redLight);
        if (i % 2 == 0)
            b.tube(p * 9.452 + up * 111.957, p * 9.452 + up * (113.27 + i % 3), .062, iron, 5);
    }
    b.tube(up * 112.72, up * 115.601, .122, zinc, 8);
    b.box(up * 115.708, .228, .217, .238, redLight);
}
} // namespace
std::span<const Group> tokyo() {
    static constexpr Group landmarks[] = {{t1, 176., 1044., terminalOne, "Haneda Terminal 1"},
                                          {t2, 325., 942., terminalTwo, "Haneda Terminal 2"},
                                          {t3, 441., 535., terminalThree, "Haneda Terminal 3"},
                                          {tower, 304., 783., towers, "Haneda Control Tower"}};
    return landmarks;
}
} // namespace frog::airside
