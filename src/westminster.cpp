#include "westminster.hpp"
#include "banner.hpp"

#include <algorithm>

namespace frog::architecture {
namespace {
constexpr Vec3 east{1, 0, 0}, south{0, 0, 1};
constexpr Paint anston{0xa59176, ashlar}, carved{0xc5b497, ashlar}, gilded{0xdab878, steel},
    shadowStone{0x736453}, sill{0x90806d, ashlar}, greyGlass{0x313a3a, glass}, dark{0x252e31},
    lead{0x52606a, steel}, standingSeam{0x7a8182, steel}, brassy{0xb18c49, steel}, portland{0xc1beb3, ashlar},
    limestone{0xaca89d, ashlar}, chalk{0xd8d5c9, ashlar}, shadowGrey{0x77736c}, patina{0x68897a, steel},
    roofTile{0x533d37}, glow{0xf9cf90, litOffice}, casement{0x44555e, office}, bronze{0x34413e, steel};

Vec3 across(Vec3 n) {
    return cross(up, n);
}

// Front-facing ornament is a shallow stack of planar inlays. Shafts,
// cornices and projecting buttresses have returns and cast real shadows.
void panel(Builder& b, Vec3 p, Vec3 n, double w, double h, Paint paint) {
    b.panel(p, across(n) * (.5 * w), up * (.5 * h), paint);
}
void relief(Builder& b, Vec3 p, Vec3 n, double w, double h, double depth, Paint paint) {
    auto t = across(n) * (.5 * w), rise = up * (.5 * h), d = n * depth;
    b.panel(p + d, t, rise, paint);
    b.panel(p + t + d * .5, d * -.5, rise, paint);
    b.panel(p - t + d * .5, d * .5, rise, paint);
    b.panel(p + rise + d * .5, t, d * -.5, paint);
    b.panel(p - rise + d * .5, t, d * .5, paint);
}
void block(Builder& b, double x0, double x1, double z0, double z1, double y0, double y1, Paint paint) {
    b.box({(x0 + x1) * .5, (y0 + y1) * .5, (z0 + z1) * .5}, x1 - x0, y1 - y0, z1 - z0, paint);
}
void band(Builder& b, Vec3 foot, double y, double w, double d, double h, Paint paint) {
    b.box(foot + up * y, w, h, d, paint);
}
void cone(Builder& b, Vec3 p, double r, double height, Paint paint, int count = 6) {
    for (int j = 0; j < count; ++j) {
        auto a = ring(j * 2. * pi / count, r), c = ring((j + 1) * 2. * pi / count, r);
        b.triangle(p + a, p + c, p + up * height, paint);
    }
}
void shaft(Builder& b, Vec3 p, double y0, double y1, double r, Paint paint, int sides = 8) {
    b.tube(p + up * y0, p + up * y1, r, paint, sides);
}
// Square and octagonal pinnacles form a second silhouette above the roof
// line. The stem and crown are kept separate from the roof in plan.
void pinnacle(Builder& b, Vec3 p, double h, double w, Paint color = carved, bool high = false) {
    shaft(b, p, -.22 * h, .43 * h, .54 * w, color, 4);
    shaft(b, p, .36 * h, .47 * h, .69 * w, sill, 4);
    cone(b, p + up * (.465 * h), .55 * w, .54 * h, color, 4);
    if (high) {
        shaft(b, p, .62 * h, .676 * h, .39 * w, carved, 6);
        shaft(b, p, .78 * h, .83 * h, .25 * w, color, 4);
        shaft(b, p, .88 * h, 1.07 * h, .06 * w, gilded, 4);
    }
}

// A stack of stone mullions and pointed trefoil heads. The tracery's
// lower points are on a single plane between the dark panes and sill.
void lancets(Builder& b, Vec3 p, Vec3 n, double w, double h, int count, Paint glass, bool detailed = true) {
    auto t = across(n);
    panel(b, p + up * (h * .5) + n * .019, n, w + .21, h + .19, shadowStone);
    panel(b, p + up * (h * .5) + n * .048, n, w, h, glass);
    double pitch = w / count, cap = std::min(.18 * h, .56 * pitch);
    for (int j = 0; j < count; ++j) {
        auto a = p + t * (j * pitch - .5 * w) + n * .089;
        if (j > 0)
            panel(b, a + up * (h * .5), n, std::min(.126, pitch * .15), h + .14, carved);
        if (detailed) {
            auto v = a + up * h;
            b.triangle(v - up * cap, v + t * (pitch * .5), v, carved);
            b.triangle(v + t * pitch, v + t * (pitch * .5), v + t * pitch - up * cap, carved);
        }
    }
    panel(b, p + up * (.56 * h) + n * .107, n, w, .10, carved);
    if (detailed) {
        panel(b, p + up * (.83 * h) + n * .112, n, w, .057, sill);
        panel(b, p - up * .092 + n * .103, n, w + .35, .122, carved);
    }
}

void wing(Builder& b, double x0, double x1, double z0, double z1, double h, double pitch = 4.) {
    double w = x1 - x0, d = z1 - z0;
    Vec3 p{(x0 + x1) * .5, h, (z0 + z1) * .5};
    block(b, x0, x1, z0, z1, -3.5, h, anston);
    b.box(p, w + .45, .58, d + .45, carved);
    b.taper(p, p + up * pitch, w, d, w > d ? w - std::min(.5 * w, pitch * 1.65) : 1.2,
            w > d ? 1.2 : d - std::min(.5 * d, pitch * 1.65), lead);
}
void narrowWindows(Builder& b, Vec3 base, Vec3 n, double length, int count, int floors = 3) {
    double pitch = length / count;
    for (int k = 0; k < floors; ++k) {
        auto row = base + up * (3. + 6.37 * k);
        panel(b, row + n * .034, n, length, .4, sill);
        panel(b, row + up * .27 + n * .052, n, length, .19, carved);
        for (int j = 0; j < count; ++j) {
            auto q = row + up * 1.05 + across(n) * ((j + .5) * pitch - .5 * length);
            bool carvedHead = k == 2 || (k == 0 && count < 15);
            lancets(b, q, n, pitch * .59, 4.37, 2, (j + 3 * k) % 8 == 1 ? glow : greyGlass, carvedHead);
        }
    }
}

// Each run starts and ends at a projecting square pavilion. Window
// transoms and stone spandrels line up even where the facade steps.
void riverFront(Builder& b, Vec3 foot, Vec3 n, double width, int bays, double parapet) {
    auto t = across(n);
    bool tall = parapet > 26.;
    double pitch = width / bays;
    for (int k = 0; k < 3; ++k) {
        double y = k == 0 ? 3.61 : k == 1 ? 9.98 : 18.11;
        double h = k == 0 ? 4.62 : k == 1 ? 6.24 : parapet - 19.35;
        relief(b, foot + up * (y - .55), n, width + .12, .49, .38, carved);
        panel(b, foot + up * (y - .98) + n * .034, n, width, .41, shadowStone);
        for (int i = 0; i < bays; ++i) {
            auto p = foot + t * ((i + .5) * pitch - .5 * width) + up * y;
            auto glass = (i + 4 * k) % 9 == 2 ? glow : ((i + 2 * k) % 3 ? greyGlass : casement);
            lancets(b, p, n, pitch * (tall ? .56 : .59), h, 3, glass);
            panel(b, p + n * .121 + up * (.34 * h), n, pitch * .61, .096, sill);
            auto apron = p + up * (h - .18);
            relief(b, apron, n, .61 * pitch, .17, .16, carved);
            if (k < 2) {
                auto band = p + up * (h + .56);
                panel(b, band + n * .036, n, pitch * .803, .73, sill);
                for (int j = -1; j <= 1; ++j) {
                    auto q = band + t * (pitch * .212 * j);
                    panel(b, q + n * .065, n, .48, .54, carved);
                    panel(b, q + n * .084, n, .26, .34, shadowStone);
                }
            }
            if (!k)
                panel(b, p - up * 2.14 + n * .04, n, pitch * .34, 1.42, dark);
        }
    }
    relief(b, foot + up * parapet, n, width + .73, .56, .47, carved);
    for (int i = 0; i <= bays; ++i) {
        auto p = foot + t * (pitch * i - .5 * width);
        relief(b, p + up * (parapet * .49), n, .61, parapet * 1.04, .82, anston);
        panel(b, p + n * .84 + up * (parapet * .54), n, .22, parapet * .83, carved);
        for (double y : {3., 9.26, 17.44, parapet - .51})
            relief(b, p + up * y + n * .56, n, .92, .36, .41, carved);
        pinnacle(b, p + n * .44 + up * parapet, 4.14 + (i % 3 == 0 ? 1.21 : 0.), 1.04);
        if (i < bays) {
            auto q = p + t * (.5 * pitch) + n * .24 + up * parapet;
            pinnacle(b, q, 2.32, .47);
            relief(b, q + up * .51, n, pitch - .55, .71, .19, anston);
            for (int k = -2; k <= 2; ++k)
                panel(b, q + t * (k * .139 * pitch) + up * .48 + n * .22, n, .25, .36, shadowStone);
        }
    }
}
void pavilion(Builder& b, Vec3 p, double h, bool outside) {
    double r = outside ? 4.89 : 4.68;
    b.box(p + up * (h * .5 - 1.), 2 * r, h + 2., 2 * r, anston);
    for (int side = 0; side < 4; ++side) {
        auto n = ring(side * pi * .5), t = across(n);
        auto front = p + n * r;
        double centre = p.z > 0 ? 123.81 : -113.41;
        bool street = side == 0 || (outside && (p.z - centre) * n.z > 0.);
        if (street)
            riverFront(b, front, n, 2 * r, 2, 26.74);
        else if (side == 2 && outside)
            narrowWindows(b, front, n, 2. * r - .96, 2);
        for (int j = -1; j <= 1; ++j)
            lancets(b, front + t * (2.47 * j) + up * 27.69, n, 1.54, h - 28.44, 2, greyGlass);
        auto edge = front + t * r;
        b.box(edge + up * (h * .5), 1.33, h, 1.33, carved);
        relief(b, front + up * (h - .56), n, 2 * r + .72, .39, .62, carved);
        pinnacle(b, edge + up * (h - .37), 8.44, 1.71, carved, true);
        shaft(b, edge, 26.5, 27.2, 1.14, sill, 6);
        shaft(b, edge, h - .49, h + .42, 1.17, carved, 6);
        pinnacle(b, front + t * 2.43 + up * h, 3.88, .81);
        pinnacle(b, front - t * 2.43 + up * h, 3.88, .81);
        pinnacle(b, front + up * h, 5.29, 1.1, anston, true);
    }
    b.box(p + up * (h - .18), 2 * r + .39, .64, 2 * r + .39, sill);
    b.taper(p + up * h, p + up * (h + 2.31), 2 * r - .79, 2 * r - .79, 1.1, 1.1, lead);
}

// The State Entrance is a passage at the west end of the Lords court.
// Build its springing, pointed vault and two pier walls around clear air.
void victoria(Builder& b) {
    constexpr Vec3 base{-34.37, 0, 127.45};
    auto curve = [](double z) {
        return 8.43 + 7.18 * std::sqrt(std::max(0., 1. - std::pow(.42 + .58 * std::abs(z) / 5., 2.)));
    };
    for (double s : {-1., 1.})
        b.box(base + up * 6. + south * (7.5 * s), 19.92, 19.6, 5.0, anston);
    for (int i = 0; i < 16; ++i) {
        double z = -5. + 10. * i / 16, next = z + .625;
        auto a = base + south * z + up * curve(z), c = base + south * next + up * curve(next);
        auto edge = east * 9.96;
        b.quad(a - edge, a + edge, c + edge, c - edge, sill);
        for (double s : {-1., 1.}) {
            auto p = a + edge * s, q = c + edge * s;
            if (s > 0)
                std::swap(p, q);
            b.quad(p, q, q + up * (15.92 - q.y), p + up * (15.92 - p.y), anston);
            b.tube(p + edge * (.024 * s), q + edge * (.024 * s), .49, carved, 6);
        }
    }
    // A short flight of steps and a pair of recessed doors at the far
    // end of the entrance. Keep the coachway clear across the tower.
    for (int j = 0; j < 10; ++j)
        b.box(base + east * (11.34 + .329 * j) + up * (.12 * j), .39, 1.67, 8.97, sill);
    auto doors = base + east * 15.55;
    for (double s : {-1., 1.}) {
        auto p = doors + south * (s * 1.76);
        panel(b, p + up * 5.33, east * (-1.), 3.43, 6.51, dark);
        for (int j = -1; j <= 1; ++j)
            panel(b, p - east * .062 + south * (j * .91) + up * 5.28, east * (-1.), .79, 5.49, {0x462e22});
        lancets(b, p + up * 8.95, east * (-1.), 3.23, 4.53, 4, glow);
    }
    for (double x : {-7.17, .02, 7.17}) {
        for (int i = 0; i < 12; ++i) {
            double z = -5. + 10. * i / 12., next = z + 10. / 12.;
            b.tube(base + Vec3{x, curve(z), z}, base + Vec3{x, curve(next), next}, .27, carved, 6);
        }
        auto p = base + east * x;
        shaft(b, p, 11.81, 15.22, .074, bronze, 5);
        shaft(b, p, 10.71, 11.93, .38, glow, 6);
        cone(b, p + up * 11.94, .47, .44, bronze);
    }
    b.box(base + up * 49.52, 19.92, 68.04, 19.92, anston);
    for (double y : {17.61, 27.28, 36.95, 46.62, 50.28, 68.44, 71.87, 79.3, 83.71}) {
        band(b, base, y, 20.8, 20.8, .55, carved);
        band(b, base, y - .54, 20.27, 20.27, .37, sill);
    }
    for (int j = 0; j < 4; ++j) {
        Vec3 n = ring(pi * .5 * j), t = across(n);
        auto face = base + n * 9.96;
        for (int i = -1; i <= 1; ++i) {
            auto p = face + t * (4.31 * i);
            for (int k = 0; k < 4; ++k) {
                double y = 19. + 9.67 * k;
                if (k < 3)
                    lancets(b, p + up * y, n, 2.35, 6.21, 2, (j + k + i) % 4 == 0 ? glow : greyGlass);
                panel(b, p + up * (y - 1.33) + n * .49, n, 2.93, .47, sill);
            }
            lancets(b, p + up * 51.85, n, 3.31, 14.66, 3, dark);
            lancets(b, p + up * 72.92, n, 3.28, 5.05, 3, shadowStone);
            lancets(b, p + up * 80.33, n, 2.79, 2.18, 3, sill, false);
            pinnacle(b, p + up * 83.61, 4.77, .88);
            if (std::abs(n.z) > .1)
                lancets(b, p + up * 5.63, n, 2.33, 8.23, 2, dark);
        }
        for (int k = 0; k < 4; ++k) {
            auto p = face + t * ((k - 1.5) * 4.31);
            relief(b, p + up * 50., n, .58, 65.9, .57, carved);
            relief(b, p + up * 58., n, .97, 16.5, .72, anston);
            pinnacle(b, p + up * 82.91, 7.46, 1.22, carved, true);
        }
        for (double s : {-1., 1.}) {
            auto p = face + t * (5.38 * s);
            relief(b, p + up * 5.4, n, .89, 12.2, 1.27, carved);
            pinnacle(b, p + n * .63 + up * 11.4, 6., 1.19, carved, true);
        }
        auto p = base + (n + t) * 9.44;
        // Four octagonal turrets extend above the square parapet.
        shaft(b, p, -3., 86.0, 2.27, anston, 8);
        for (int i = 0; i < 8; ++i) {
            auto normal = ring((i + .5) * pi * .25);
            auto face = p + normal * 2.13;
            panel(b, face + up * 52.11, normal, .71, 61., sill);
            panel(b, face + up * 52.11 + normal * .029, normal, .39, 60.9, carved);
            lancets(b, face + up * 74.8 + normal * .074, normal, .89, 9.68, 1, dark, false);
        }
        for (double y : {16.9, 26.9, 36.5, 46.2, 50., 68., 71.7, 84.8})
            shaft(b, p, y, y + .71, 2.62, carved, 8);
        b.tube(p + up * 85.31, p + up * 90.91, 1.58, shadowStone, 8, true);
        for (int i = 0; i < 8; ++i)
            shaft(b, p + ring(i * pi * .25, 1.58), 85.48, 91.61, .221, carved, 5);
        for (int k = 0; k < 4; ++k)
            pinnacle(b, p + ring(k * pi * .5, 1.7) + up * 86., 6.64, .92);
        cone(b, p + up * 90.84, 1.98, 7.66, carved, 8);
        shaft(b, p, 92., 92.49, 1.99, sill, 8);
        shaft(b, p, 94., 94.44, 1.32, carved, 8);
    }
    // The 98.5 m corner finials flank a central flagstaff. The surveyed
    // overall height includes a further 22 m to its head.
    b.taper(base + up * 83.51, base + up * 93.8, 9.47, 9.47, 3.01, 3.01, lead);
    b.tube(base + up * 91., base + up * 97.88, 1.5, lead, 8, true);
    for (double y : {93.84, 96.45, 97.72})
        shaft(b, base, y, y + .31, 1.71, gilded, 8);
    b.tube(base + up * 97.58, base + up * 120.29, .196, iron, 8, true);
    cone(b, base + up * 120.1, .39, .4, gilded);
    banner(b, base + up * 115.16, 7.3152, 3.6576, palaceLight);
}

// Eight glazed sides flank the ventilation stack over the Central Lobby.
// The base openings and stone ribs continue into the perforated spire.
void centralTower(Builder& b) {
    constexpr Vec3 p{-4.65, 0, 5.12};
    shaft(b, p, 20., 50.1, 9.53, anston, 8);
    shaft(b, p, 48.6, 62.1, 6.97, dark, 8);
    for (double y : {31.2, 48.6, 50.03, 60.69})
        shaft(b, p, y, y + .66, y > 51. ? 8.4 : 10.04, carved, 8);
    for (int i = 0; i < 8; ++i) {
        auto v = ring(i * pi / 4), n = ring((i + .5) * pi / 4);
        auto t = across(n);
        for (double s : {-1., 1.}) {
            lancets(b, p + n * 8.86 + t * (1.52 * s) + up * 32.6, n, 2.33, 14.7, 2, greyGlass);
            b.tube(p + n * 6.65 + t * (2.42 * s) + up * 60., p + n * .36 + t * (s * .127) + up * 89.6, .19,
                   carved, 5);
        }
        auto c = p + v * 9.21;
        shaft(b, c, 25., 52.14, 1.01, carved, 6);
        pinnacle(b, c + up * 51.8, 11., 1.93, carved, true);
        auto rib = p + v * 7.37;
        shaft(b, rib, 48., 61.73, 1.08, carved, 6);
        pinnacle(b, rib + up * 60.91, 10.83, 1.72, carved, true);
        for (double offset : {-1.18, 1.18}) {
            auto q = p + n * 6.74 + t * offset;
            panel(b, q + up * 55.24, n, .29, 10.5, carved);
        }
        b.tube(p + v * 7.44 + up * 61., p + v * .41 + up * 90., .28, carved, 6);
    }
    cone(b, p + up * 61., 6.63, 29.18, shadowStone, 8);
    for (int i = 0; i < 9; ++i) {
        double t = i * .108;
        shaft(b, p, 61.29 + 28. * t, 61.65 + 28. * t, 7.4 - 6.35 * t, carved, 8);
    }
    b.tube(p + up * 88.97, p + up * 91.4, .21, gilded, 8, true);
}

void hall(Builder& b) {
    constexpr Vec3 p{-55.8, 0, -41.6};
    band(b, p, 7.21, 26.97, 75.2, 21.71, sill);
    // The medieval hall has a continuous gabled roof, tall side bays
    // and an unbroken ridge. Keep its northern window under the gable.
    b.taper(p + up * 17.91, p + up * 29., 27.21, 75.29, .86, 75.29, lead);
    for (double s : {-1., 1.}) {
        auto n = east * s;
        auto face = p + n * 13.49;
        for (int j = 0; j < 12; ++j) {
            auto q = face + south * ((j - 5.5) * 6.22);
            lancets(b, q + up * 6.51, n, 2.74, 9.42, 3, greyGlass);
            auto rib = q + south * 3.11;
            b.taper(rib + n * .76 - up * 2., rib + up * 17.64, 2.51, 1.22, .96, .92, anston);
            b.tube(rib + up * 18., rib - n * 13.01 + up * 29., .13, standingSeam, 4);
        }
        auto front = p + south * (37.61 * s), t = across(south * s);
        b.triangle(front - t * 13.43 + up * 17.97, front + t * 13.43 + up * 17.97, front + up * 29., anston);
        for (double k : {-1., 1.}) {
            auto c = front + t * (12. * k);
            band(b, c, 9.4, 3.73, 4.31, 22.96, anston);
            band(b, c, 20.8, 4.12, 4.75, .59, carved);
            for (double i : {-1., 1.})
                pinnacle(b, c + t * (1.55 * i) + up * 20.89, 3.19, .83);
            b.tube(front + t * (13.48 * k) + up * 17.91, front + up * 29.2, .37, carved, 4);
        }
        panel(b, front + south * (s * .05) + up * 3., south * s, 5.92, 6.86, dark);
        lancets(b, front + south * (s * .068) + up * 9.18, south * s, 8.64, 10.72, 7, greyGlass);
        for (int j = -2; j <= 2; ++j)
            lancets(b, front + south * (s * .1) + t * (j * 1.31) + up * 20., south * s, .95,
                    4.21 - std::abs(j) * .98, 1, dark);
        pinnacle(b, front + up * 28.61, 4.61, 1.14);
    }
}

// River projections are placed over the transferred footprint rings of
// the Victoria and Commons wings. Local x=53.8 is the edge of the quay.
void terrace(Builder& b) {
    block(b, 39.1, 53.83, -128.3, 138.41, -6., .73, sill);
    block(b, 46.1, 54.03, -128.6, 138.7, .72, .97, carved);
    block(b, 53.3, 54.08, -128.5, 138.6, 1., 1.84, anston);
    block(b, 53.15, 54.22, -128.6, 138.7, 1.81, 2.03, carved);
    for (int i = 0; i < 27; ++i) {
        double z = -103.39 + i * 8.35;
        auto p = Vec3{53.9, 0, z};
        b.taper(p - up * 4.82, p + up * 2.69, 1.56, 1.76, .91, 1.17, sill);
        b.box(p + up * 2.64, 1.23, .34, 1.54, carved);
        if (i % 2 == 0) {
            shaft(b, p, 2.72, 5.18, .116, bronze, 6);
            b.taper(p + up * 5., p + up * 5.81, .37, .37, .58, .58, glow);
            cone(b, p + up * 5.82, .44, .51, bronze, 4);
            b.meshes.back().lights.push_back({b.origin+b.rotate(p+up*5.5),false});
        }
    }
    // The low awnings outside the Lords' terrace restaurant.
    for (int j = 0; j < 8; ++j) {
        auto p = Vec3{47., .91, 42. + 7.66 * j};
        b.taper(p + up * 2.75, p + up * 3.72, 7.81, 7.63, 4.74, 5.41, {0xe3e0d6});
        for (double s : {-1., 1.}) {
            auto q = p + east * 3.72 + south * (s * 3.62);
            shaft(b, q, 0., 2.84, .093, zinc, 4);
        }
    }
}

// Commons and Lords chambers, their transverse ranges, the cloister and
// yards. Keep the courtyard at the clock tower open onto Bridge Street.
void parliamentaryRanges(Builder& b) {
    wing(b, -12.51, 8.47, -84.71, -37.19, 27.32, 4.52);
    wing(b, -20.14, 8.23, -41.3, -22.42, 26.58, 5.72);
    wing(b, -17., -8.12, -133.5, -80.73, 23.38);
    wing(b, -9.95, -1.83, -121., -80.61, 23.38);
    wing(b, -11.04, 42.26, -127.62, -118.78, 23.43, 3.3);
    wing(b, -41.41, 41.63, -84.69, -76.81, 19.64);
    wing(b, -43.8, 28.65, -43.72, -35.99, 19.64);
    wing(b, -74.83, 24.41, -4.3, 10.26, 26.1, 4.48);
    wing(b, -43.24, -34.46, 10.21, 117.34, 23.22, 2.89);
    wing(b, -42.98, 25.1, 35.45, 45.38, 23.32);
    wing(b, -12.96, 4.77, 9.73, 123.75, 24.79, 3.86);
    // Stop the raised range short of the entrance and leave the threshold
    // clear to the first step of the stair.
    wing(b, -18.73, 39.11, 117.55, 132.6, 22.03);
    block(b, -24.46, -18.73, 117.55, 132.6, 15.36, 22.03, anston);
    block(b, -24.46, -18.73, 117.55, 122.45, -2.14, 15.41, anston);
    wing(b, -28.81, 41.31, 131.45, 138.02, 24.4, 3.21);
    wing(b, -5., 29., 79.42, 88.43, 19.8);
    wing(b, -42.34, -8.19, 88.74, 94.8, 17.);
    wing(b, -22.75, -15.56, -77., -38., 14.02);
    narrowWindows(b, {15.6, 0, -127.64}, south * (-1), 52.9, 11);
    narrowWindows(b, {6.25, 0, 138.04}, south, 69.65, 14);
    narrowWindows(b, {-43.29, 0, 63.66}, east * (-1), 106.21, 19);
    narrowWindows(b, {-17.06, 0, -106.4}, east * (-1), 49.7, 10);
    narrowWindows(b, {-31.35, 0, -84.73}, south * (-1), 21.66, 5, 2);
    narrowWindows(b, {-59.05, 0, 10.29}, south, 30.73, 7);
    narrowWindows(b, {-74.86, 0, 3.1}, east * (-1), 13.81, 3);
    narrowWindows(b, {-59.43, 0, -4.32}, south * (-1), 29.9, 7);
    for (double z : {-4.39, 10.3}) {
        for (int i = 0; i < 8; ++i) {
            auto edge = Vec3{-74.3 + i * 4.37, 0, z};
            band(b, edge, 12.7, .86, 1.23, 26.47, anston);
            pinnacle(b, edge + up * 25.7, 5.94, 1.12, carved);
        }
    }
    // The Clock Tower's river-side gallery has a screened roof line.
    for (int i = 0; i < 11; ++i) {
        auto edge = Vec3{-10.82 + 4.82 * i, 0, -127.91};
        relief(b, edge + up * 11.6, south * (-1.), .63, 23.83, .61, anston);
        pinnacle(b, edge + up * 23.1, 5.7, 1.01);
        for (double y : {3.16, 9.51, 15.91, 22.92})
            relief(b, edge + up * y, south * (-1.), .94, .42, .85, carved);
    }
    for (double y : {3.16, 9.51, 15.91, 22.92})
        relief(b, {14.25, y, -127.71}, south * (-1.), 50.86, .47, .39, carved);
    // Light courts behind the river rooms and the two main chambers.
    for (double z : {-66.91, 5.21, 77.46})
        narrowWindows(b, {17.21, 0, z}, east * (-1.), 57.54, 9);
    narrowWindows(b, {5., 0, 45.43}, south, 39.1, 8);
    narrowWindows(b, {2., 0, 117.51}, south * (-1.), 38.1, 8);
    narrowWindows(b, {-34.42, 0, 63.66}, east, 104.4, 16);
    for (int i = 0; i < 10; ++i) {
        auto p = Vec3{-43.4, 0, 12.02 + 11.22 * i};
        band(b, p, 11.28, 1.54, 2.17, 25.7, anston);
        pinnacle(b, p + up * 23.9, 7.72, 1.51, carved, true);
    }
    for (int j = 0; j < 10; ++j) {
        auto p = Vec3{-17.37, 0, -130.3 + j * 4.91};
        band(b, p, 10.11, 1.46, 1.18, 24., anston);
        pinnacle(b, p + up * 22., 5.18, 1.18, carved, true);
    }
    // Lower chimney stacks flank the ventilating lanterns across the
    // courts. Vary their shoulders to pick up the separate roof pitches.
    for (int i = 0; i < 15; ++i) {
        double z = -92. + 14.1 * i;
        auto p = Vec3{23.9, 0, z};
        double y = (z > -25.3 && z < 35.9 ? 28.6 : 25.3) + (i % 3) * 1.1;
        band(b, p, y - 2.51, 2.04, 1.67, 9.79, sill);
        band(b, p, y + 2.32, 2.37, 1.98, .61, anston);
        for (double s : {-1., 1.})
            shaft(b, p + east * (s * .47), y + 2.54, y + 3.27, .36, shadowStone, 6);
    }
    // Paired high ventilation lanterns break up the long roof ridges.
    struct Vent {
        double x, z, h;
    };
    for (Vent v : {Vent{-4.1, -80.2, 47.9}, Vent{-12.6, 40.1, 50.7}, Vent{30.2, 5.3, 46.82},
                   Vent{17.2, -122.5, 39.4}}) {
        auto p = Vec3{v.x, 0, v.z};
        b.box(p + up * ((v.h - 8) * .5), 4.43, v.h - 8., 4.43, anston);
        for (int s = 0; s < 4; ++s) {
            auto n = ring(s * pi * .5);
            lancets(b, p + n * 2.22 + up * (v.h - 16.25), n, 2.64, 7.72, 3, dark);
            pinnacle(b, p + (n + across(n)) * 2.04 + up * (v.h - 9.2), 6.13, .81, anston, true);
        }
        band(b, p, v.h - 8., 5.03, 5.03, .74, carved);
        b.taper(p + up * (v.h - 8.), p + up * (v.h - .93), 4.9, 4.9, .63, .63, lead);
        cone(b, p + up * (v.h - 1.), .54, 1., brassy);
    }
}

void riverWing(Builder& b, double begin, double end, double x, double y, int count) {
    wing(b, 17.23, x, begin, end, y - .22, 3.2);
    riverFront(b, {x, 0, (begin + end) * .5}, east, end - begin, count, y);
}
} // namespace

void palaceOfWestminster(Builder& b) {
    riverWing(b, -99.12, -34.74, 42.54, 23.71, 14);
    riverWing(b, 45.41, 109.61, 42.31, 23.71, 14);
    riverWing(b, -25.32, 35.88, 42.82, 27.05, 12);
    for (double z : {-30.07, 40.74})
        pavilion(b, {38.91, 0, z}, 35.71, false);
    for (double z : {-123.43, -103.76, 113.95, 133.49})
        pavilion(b, {48.49, 0, z}, 34.06, true);
    for (double z : {-113.41, 123.81}) {
        block(b, 28.08, 52.02, z - 5.08, z + 5.08, -3., 26.94, anston);
        riverFront(b, {52.02, 0, z}, east, 9.92, 2, 27.02);
        narrowWindows(b, {35.51, 0, z + (z < 0 ? -5.1 : 5.1)}, south * (z < 0 ? -1. : 1.), 15., 3);
    }
    terrace(b);
    parliamentaryRanges(b);
    hall(b);
    centralTower(b);
    victoria(b);
    floodlitStone(b, palaceLight);
}

namespace {
// A range is aligned to its street, with its courtyard behind the
// horizontal facade. The ends of County Hall converge by about 14 m.
struct Range {
    Vec3 p, n;
    double length;
    Range(Vec3 a, Vec3 c) : p((a + c) * .5), n(cross(unit(c - a), up)), length(frog::length(c - a)) {}
    Vec3 point(double u, double y = 0., double out = 0.) const {
        return p + across(n) * u + n * out + up * y;
    }
    void span(Builder& b, double y, double h, double depth, Paint paint) const {
        relief(b, p + up * y, n, length, h, depth, paint);
    }
};

void niche(Builder& b, Vec3 p, Vec3 n, double r, double h, Paint paint) {
    auto t = across(n);
    auto spring = p + up * (h - r);
    panel(b, (p + spring) * .5, n, 2. * r, h - r, paint);
    for (int j = 0; j < 10; ++j) {
        auto at = [&](int k, double r) {
            return spring + (t * std::cos(k * pi / 10) + up * std::sin(k * pi / 10)) * r;
        };
        b.triangle(spring, at(j, r), at(j + 1, r), paint);
        b.quad(at(j, r), at(j, r + .22), at(j + 1, r + .22), at(j + 1, r), chalk);
    }
    for (double s : {-1., 1.})
        relief(b, (p + spring) * .5 + t * (s * (r + .1)), n, .22, h - r, .22, chalk);
}

void sash(Builder& b, Vec3 p, Vec3 n, double w, double h, int key, bool detail = false) {
    auto t = across(n);
    panel(b, p + n * .026, n, w + .26, h + .27, shadowGrey);
    panel(b, p + n * .063, n, w, h, key % 7 == 0 ? glow : casement);
    panel(b, p + n * .079, n, .085, h, portland);
    panel(b, p + up * (h * .03) + n * .082, n, w, .096, portland);
    if (detail) {
        for (double s : {-1., 1.}) {
            panel(b, p + up * (s * h * .26) + n * .085, n, w, .043, limestone);
            panel(b, p + t * (s * w * .266) + n * .085, n, .046, h, limestone);
        }
        relief(b, p - up * (h * .5 + .119), n, w + .47, .22, .33, chalk);
    }
}

// Weathered copper around the two rows of dormers and the rooftop
// lantern is much cooler than the dark clay tiles.
void dormer(Builder& b, Vec3 p, Vec3 n, bool upper, int key) {
    double w = upper ? 1.61 : 2.09, h = upper ? 1.98 : 2.53;
    double depth = 1.68;
    relief(b, p + n * (-depth) + up * (h * .5), n, w, h, depth, patina);
    Vec3 t = across(n);
    auto top = p + up * h;
    auto a = top - t * (w * .64), c = top + t * (w * .64);
    auto q = top + up * (upper ? .26 : .48);
    b.triangle(a, c, q, patina);
    b.quad(a, q, q - n * 2., a - n * 2., patina);
    b.quad(q, c, c - n * 2., q - n * 2., patina);
    sash(b, p + up * (.48 * h), n, .68 * w, .76 * h, key);
}
void chimney(Builder& b, Vec3 p) {
    b.taper(p + up * 28.55, p + up * 40.82, 2.13, 2.32, 1.94, 2.12, limestone);
    for (double y : {32.1, 36.7, 39.5, 40.68})
        band(b, p, y, 2.29, 2.39, .33, chalk);
    band(b, p, 41.08, 2.18, 2.28, .31, shadowGrey);
    for (double s : {-1., 1.})
        b.tube(p + up * 41. + south * (s * .54), p + up * 41.55 + south * (s * .54), .28, sill, 6, true);
}

// End gables of the long river wings. A shallow fanlight above tall
// glazing and heavy voussoirs around the public doorway carry around
// onto the two returns.
void endBay(Builder& b, const Range& f, double u) {
    Vec3 n = f.n;
    auto face = f.point(u, 0., .58);
    relief(b, f.point(u, 12.98), n, 9.42, 30.18, .57, portland);
    for (double s : {-1., 1.}) {
        auto a = face + across(n) * (s * 3.76);
        relief(b, a + up * 13.24, n, 1.56, 26.8, .32, limestone);
        relief(b, a + up * 24.82, n, 1.88, .63, .49, chalk);
        relief(b, a + up * 8., n, 1.88, .37, .41, chalk);
    }
    niche(b, face + n * .044 + up * 11.18, n, 2.36, 11.5, greyGlass);
    for (double s : {-1., 1.}) {
        auto mullion = face + across(n) * (s * .88);
        panel(b, mullion + up * 16.26 + n * .097, n, .35, 10.4, chalk);
        panel(b, mullion + up * 8.44 + n * .097, n, .18, 3.94, bronze);
    }
    panel(b, face + up * 20.11 + n * .103, n, 4.82, .34, chalk);
    panel(b, face + up * 15.22 + n * .103, n, 4.83, .44, portland);
    sash(b, face + up * 8.42, n, 4.62, 4.16, 0);
    niche(b, face + n * .06 + up * .17, n, 2.31, 5.73, dark);
    relief(b, face + up * 5.47, n, 5.13, .46, .54, chalk);
    relief(b, face + up * 26.35, n, 10.46, .74, .52, chalk);
}

// Stone barrel vault over the Westminster Bridge Road carriage entrance.
// The far arch also opens onto the courtyard. The banding stops at the piers.
void countyGate(Builder& b, const Range& f, double depth) {
    auto n = f.n;
    auto arch = [&](int j, double r) {
        double a = (j / 16. - .5) * pi;
        return f.point(r * std::sin(a), 9. + r * std::cos(a));
    };
    for (int j = 0; j < 16; ++j) {
        auto a = arch(j, 4.5), c = arch(j + 1, 4.5);
        auto p = a + up * (25.955 - a.y), q = c + up * (25.955 - c.y);
        auto back = n * depth;
        b.quad(a, c, q, p, portland);
        b.quad(c - back, a - back, p - back, q - back, portland);
        b.quad(a - back, c - back, c, a, j % 2 ? shadowGrey : limestone);
        auto lift = n * .32;
        b.quad(a + lift, c + lift, arch(j + 1, 5.33) + lift, arch(j, 5.33) + lift, j % 2 ? chalk : portland);
    }
    // Repeated ribs carry the vault into the light court.
    for (int k = 0; k < 4; ++k) {
        auto r = n * (-(.06 + .29 * k) * depth);
        for (int j = 0; j < 16; ++j)
            b.tube(arch(j, 4.46) + r, arch(j + 1, 4.46) + r, .19, portland, 5);
    }
    for (int j = -1; j <= 1; ++j) {
        auto at = f.point(j * 3.17, 18.04, .052);
        sash(b, at, n, 1.98, 2.91, j + 3, true);
        relief(b, at + up * 1.79, n, 2.71, .28, .38, chalk);
        sash(b, at + up * 4.79, n, 1.91, 1.92, j + 2, true);
    }
    relief(b, f.point(0., 14.87), n, 12.29, .69, .51, chalk);
    for (double s : {-1., 1.}) {
        relief(b, f.point(5.24 * s, 4.25), n, 1.51, 10., .53, limestone);
        relief(b, f.point(5.24 * s, 17.45), n, 1.51, 16.1, .39, portland);
        relief(b, f.point(5.24 * s, 20.5), n, 1.89, .89, .51, chalk);
        for (int j = 0; j < 7; ++j)
            relief(b, f.point(5.24 * s, 3.12 + j * .97, .51), n, 1.59, .78, .18, chalk);
        for (double y : {1.72, 5.31, 5.88}) {
            double w = (f.length - 9.) * .5;
            relief(b, f.point((4.5 + .5 * w) * s, y), n, w, y < 2. ? 6.56 : .32, y < 2. ? .17 : .39,
                   limestone);
        }
        for (int j = 0; j < 4; ++j) {
            double z = -(.06 + .29 * j) * depth;
            auto p = f.point(4.53 * s, 5.61, z);
            b.box(p, .28, 6.96, .45, portland);
            b.box(p + up * 3.17, .53, .41, .68, chalk);
            if (j < 3) {
                auto door = f.point(4.45 * s, 3., z - depth * .146);
                auto normal = east * (-s);
                niche(b, door, normal, 1.29, 4.98, bronze);
                for (double side : {-1., 1.}) {
                    auto leaf = door + normal * .04 + south * (side * .591);
                    panel(b, leaf + up * 2.88, normal, 1.04, 1.66, greyGlass);
                    panel(b, leaf + up * 1.54, normal, 1.04, .76, shadowGrey);
                    panel(b, leaf + up * 1.84 + normal * .04, normal, 1.04, .083, brassy);
                }
                panel(b, door + up * 3.91 + normal * .12, normal, 2.48, .16, limestone);
                auto light = door + up * 5.87 - east * (.21 * s);
                b.box(light, .34, .49, .51, glow);
            }
        }
    }
}

void countyWing(Builder& b, const Range& f, int count, double depth, bool river, bool gate = false) {
    auto n = f.n, t = across(n);
    double middle = gate ? 6.32 : 0.;
    auto wall = [&](double u, double length) {
        relief(b, f.point(u, 11.66, -depth), n, length, 28.59, depth, portland);
        panel(b, f.point(u, 11.66, -depth), n * (-1.), length, 28.59, limestone);
    };
    if (gate) {
        double seg = (f.length - 9.) * .5;
        for (double s : {-1., 1.})
            wall((seg * .5 + 4.5) * s, seg);
        countyGate(b, f, depth);
    } else {
        wall(0., f.length);
        f.span(b, 1.72, 6.56, .17, limestone);
        for (double y : {5.31, 5.88})
            f.span(b, y, .32, .39, chalk);
    }
    for (double y : {20.61, 25.02, 26.23})
        f.span(b, y, y > 24. ? .55 : .32, y > 24. ? .58 : .39, chalk);
    double extent = f.length - (river ? 10. : 2.1) - 2. * middle;
    double step = extent / count;
    for (int j = 0; j < count; ++j) {
        double u = (j + .5 - .5 * count) * step;
        u += u < 0. ? -middle : middle;
        int key = j * 239 + int(f.length);
        sash(b, f.point(u, 3.4, .178), n, 1.65, 2.64, key, river);
        for (int k = 0; k < 4; ++k) {
            auto p = f.point(u, 8.73 + 4.81 * k - (k == 3 ? .57 : 0.));
            double h = k == 0 ? 3.21 : k == 3 ? 1.78 : 2.64;
            sash(b, p, n, 1.61, h, key + 3 * k, river);
            if ((river || gate) && k == 0) {
                auto a = p + up * 1.9;
                relief(b, a, n, 2.34, .27, .28, chalk);
                if (j % 2 == 0) {
                    b.triangle(a - t * 1.13 + n * .14, a + t * 1.13 + n * .14, a + up * .65 + n * .14,
                               limestone);
                    b.tube(a - t * 1.21 + n * .33, a + up * .66 + n * .33, .106, chalk, 4);
                    b.tube(a + t * 1.21 + n * .33, a + up * .66 + n * .33, .106, chalk, 4);
                }
            }
        }
        if (river && j % 4 == 2)
            b.tube(f.point(u + 1.68, 5.19, .23), f.point(u + 1.68, 25.21, .23), .097, bronze, 5);
        if (river || j % 2 == 0)
            dormer(b, f.point(u, 26.28, -.18), n, false, key);
        if (j % 3 == 1)
            dormer(b, f.point(u, 29.93, -1.91), n, true, key + 1);
    }
    if (river) {
        endBay(b, f, (f.length * .5 - 4.79) * (f.p.z > 0 ? 1. : -1.));
        // Portland flags reach only as far as the existing public walk.
        // A dropped outer edge lets the quay follow the terrain underneath.
        for (int i = 0; i < 4; ++i) {
            auto a = f.point(0., 1.79, .16 + i * 1.29);
            relief(b, a, n, f.length, .148, 1.288, i % 2 ? limestone : portland);
        }
    }
    // The shallow courts are visible both through the vault and from the
    // air. Use fewer mullions on these inward-facing rows.
    for (int j = 1; j + 1 < count; j += 2) {
        double u = (j + .5 - .5 * count) * step;
        u += u < 0. ? -middle : middle;
        for (int k = 0; k < 4; ++k)
            sash(b, f.point(u, 8.73 + 4.71 * k, -depth - .03), n * (-1.), 2.35, 2.83, j + 3 * k);
    }
    // A break in the slope separates the mansard from the shallower
    // upper roof. Dormers overlap these planes instead of floating.
    auto slope = [&](double begin, double y, double end, double top) {
        Vec3 a = f.point(0., y, -begin), c = f.point(0., top, -end);
        auto w = t * (f.length * .5);
        b.quad(a - w, a + w, c + w, c - w, roofTile);
        b.quad(a + w, a + w - n * (depth - begin), c + w - n * (depth - end), c + w, roofTile);
        b.quad(c - w, c - w - n * (depth - end), a - w - n * (depth - begin), a - w, roofTile);
    };
    slope(-.13, 25.82, 3.27, 33.1);
    slope(3.27, 33.1, depth * .57, 36.68);
    auto ridge = f.point(0., 36.68, -depth * .57), gutter = f.point(0., 25.94, -depth);
    auto lengthwise = t * (f.length * .5);
    b.quad(ridge - lengthwise, ridge + lengthwise, gutter + lengthwise, gutter - lengthwise, roofTile);
    b.tube(ridge - lengthwise, ridge + lengthwise, .161, standingSeam, 5);
    for (int j = 0; j < (river ? 5 : 3); ++j)
        chimney(b, f.point((j + .5) * f.length / (river ? 5. : 3.) - .5 * f.length, 0., -4.67));
}

// A member of the County Hall colonnade. The Ionic capitals cast their
// own narrow shadows across the recessed first and second floors.
void ionic(Builder& b, Vec3 p, Vec3 n) {
    shaft(b, p, 5.21, 5.88, .87, shadowGrey);
    shaft(b, p, 5.86, 6.12, .97, chalk);
    shaft(b, p, 6.1, 19.48, .69, portland, 10);
    shaft(b, p, 19.41, 19.76, .79, limestone);
    shaft(b, p, 19.73, 20.48, .92, chalk);
    for (double s : {-1., 1.}) {
        auto q = p + across(n) * (.72 * s) + up * 20.15;
        b.tube(q, q + n * .88, .319, limestone, 8, true);
        b.tube(q + n * .87, q + n * .91, .15, shadowGrey, 6, true);
    }
    b.box(p + up * 20.58, 2.1, .34, 2.1, portland);
}

void roundel(Builder& b, Vec3 p, Vec3 n) {
    b.tube(p - n * .09, p + n * .24, .79, chalk, 14, true);
    b.tube(p + n * .17, p + n * .26, .602, limestone, 14, true);
    b.tube(p + n * .23, p + n * .29, .493, greyGlass, 14, true);
    panel(b, p + n * .31, n, .99, .056, chalk);
    panel(b, p + n * .312, n, .056, .99, chalk);
}

void portico(Builder& b) {
    constexpr int bays = 19;
    constexpr Vec3 centre{-54.27, 0., .5};
    auto radial = [](int i) {
        double a = 1.306 * (i * 2. / bays - 1.);
        return Vec3{std::cos(a), 0., std::sin(a)};
    };
    for (int i = 0; i < bays; ++i) {
        auto p = centre + radial(i) * 28.15, q = centre + radial(i + 1) * 28.15;
        auto f = Range(p, q);
        auto n = f.n, t = across(n);
        auto d = p + radial(i) * 16.42, e = q + radial(i + 1) * 16.42;
        b.quad(p - up * 2., q - up * 2., q + up * 26., p + up * 26., portland);
        b.quad(e - up * 2., d - up * 2., d + up * 26., e + up * 26., limestone);
        // The rear roof slope meets a low lead roof, following the same
        // radius as the front. No rectangular wings overhang the order.
        auto de = d + up * 25.98, ee = e + up * 25.98;
        auto dk = Vec3{1., de.y, de.z}, ek = Vec3{1., ee.y, ee.z};
        b.quad(de, ee, ek, dk, lead);
        if (i == 0 || i == bays - 1) {
            auto end = i == 0 ? d : e;
            panel(b, end + east * ((1. - end.x) * .5) + up * 12., south * (i == 0 ? -1. : 1.), 1. - end.x,
                  28., portland);
        }
        f.span(b, 1.36, 7.92, .79, limestone);
        for (double y : {5.44, 20.98, 21.89, 25.2, 26.11})
            f.span(b, y, .53, .97, chalk);
        for (int j = 0; j < 3; ++j) {
            auto a = f.point(0., 8.63 + 4.5 * j, .067);
            if (i == 9 && j < 2)
                continue;
            sash(b, a, n, 1.84, 2.79, i + j * 4, true);
        }
        if (i == 9)
            niche(b, f.point(0., 5.71, .094), n, 1.64, 7.18, dark);
        else {
            auto v = f.point(0., 11.31, .062);
            b.triangle(v - t * 1.36, v + t * 1.36, v + up * .76, chalk);
            relief(b, v, n, 2.88, .27, .34, limestone);
        }
        if (i % 2 == 1)
            roundel(b, f.point(0., 23.55, .071), n);
        else {
            auto a = f.point(0., 23.61, .094);
            b.triangle(a - up * .91, a + t * .68 + up * .49, a - t * .68 + up * .49, sill);
            relief(b, a + up * .58, n, 1.76, .26, .33, chalk);
        }
        if (i % 2 == 0)
            b.tube(f.point(0., 26.39, .71), f.point(0., 30.74, .71), .049, zinc, 5);
        ionic(b, p - radial(i) * 1.15, radial(i) * (-1.));
        // Radial tiled hips following the sweep of the stone crescent.
        auto a = p + up * 26.14 - radial(i) * .44, c = q + up * 26.14 - radial(i + 1) * .44;
        auto r = q + up * 37.53 + radial(i + 1) * 8.21, s = p + up * 37.53 + radial(i) * 8.21;
        b.quad(a, c, r, s, roofTile);
        b.quad(s, r, ee, de, roofTile);
        b.tube(a, s, .079, standingSeam, 4);
        b.tube(s, r, .13, standingSeam, 5);
        if (i % 2 == 1)
            dormer(b, f.point(0., 26.55, .14), n, true, i);
        if (i % 2 == 0)
            relief(b, f.point(0., 3.34, .84), n, 2.09, 1.97, .12, dark);
    }
    ionic(b, centre + radial(bays) * 27., radial(bays) * (-1.));
    // A paved public apron follows the recessed footprint. The outer
    // river walk, its paving and its traffic come from the city tile.
    block(b, -51.6, -25.9, -26.2, 27.36, .57, 1.94, limestone);
    for (double z : {-22., -12., 12., 22.}) {
        auto p = Vec3{-48.38, 0., z};
        band(b, p, 2.36, .54, .54, .92, bronze);
        shaft(b, p, 2.71, 6.25, .107, bronze, 6);
        b.taper(p + up * 6.14, p + up * 6.79, .36, .36, .58, .58, glow);
        cone(b, p + up * 6.77, .45, .38, bronze, 4);
    }
    for (double s : {-1., 1.}) {
        auto q = Vec3{-43.5, 0., s * 34. + .5};
        band(b, q, 13.6, 17.1, 15.26, 30.7, portland);
        band(b, q, 26.41, 17.8, 15.8, .62, chalk);
        b.taper(q + up * 26.68, q + up * 37.81, 17.7, 15.6, 8.8, 1.25, roofTile);
        endBay(b, Range(q - east * 8.56 - south * 6.35, q - east * 8.56 + south * 6.35), 0.);
        for (double t : {-1., 1.}) {
            auto p = q + south * (7.64 * t), n = south * t;
            for (int j = 0; j < 4; ++j) {
                auto a = p + east * (j * 3.4 - 6.36);
                for (int k = 0; k < 5; ++k)
                    sash(b, a + up * (3.48 + 4.8 * k), n, 1.72, k == 4 ? 1.72 : 2.92, k + j, true);
                relief(b, a + up * 10.21, n, 2.31, .25, .36, chalk);
            }
            for (double h : {5.44, 20.81, 25.24})
                relief(b, p + up * h, n, 17.47, .37, .45, chalk);
            relief(b, p - east * 8.06 + up * 13.28, n, .96, 26.29, .41, limestone);
        }
    }
}

// The windowed south wall of the court is visible through the tunnel.
void lightCourt(Builder& b) {
    constexpr Vec3 face{5.18, 0., 83.71};
    for (int j = -6; j <= 6; ++j) {
        auto at = face + east * (3.98 * j);
        if (j == 0)
            niche(b, at + up * 1.28, south, 2.6, 9.18, bronze);
        else {
            sash(b, at + up * 3.91, south, 1.92, 3.08, j + 7, true);
            sash(b, at + up * 8.44, south, 1.82, 3.53, j + 6, true);
        }
        for (int k = 0; k < 3; ++k)
            sash(b, at + up * (13.27 + k * 4.66), south, 1.79, 2.87, k + 2 * j, true);
        relief(b, at + up * 10.64, south, 2.63, .32, .41, limestone);
    }
    for (double y : {5.91, 11.42, 20.92, 24.76}) {
        if (y > 9.)
            relief(b, face + up * y, south, 53.1, .49, .57, chalk);
        else
            for (double s : {-1., 1.})
                relief(b, face + east * (s * 14.92) + up * y, south, 23.56, .46, .51, chalk);
    }
    for (double sign : {-1., 1.}) {
        auto p = face + east * (sign * 2.86);
        shaft(b, p, 0., 10.72, .41, portland, 8);
        shaft(b, p, 10.18, 10.67, .57, chalk, 8);
    }
}

void cupola(Builder& b) {
    constexpr Vec3 p{0, 0, -3.};
    shaft(b, p, 26., 42., 3.98, patina, 16);
    shaft(b, p, 40.94, 50.41, 2.34, bronze);
    for (int i = 0; i < 8; ++i) {
        auto n = ring(i * pi * .25);
        shaft(b, p + n * 3.01, 41.73, 49.76, .35, patina, 7);
        b.panel(p + n * 4.01 + up * 36.4, across(n) * .111, up * 4.43, standingSeam);
    }
    for (double h : {40.21, 41.77, 49.36})
        b.tube(p + up * h, p + up * (h + .57), h > 45. ? 3.62 : 4.37, patina, 16, true);
    cone(b, p + up * 49.81, 3.49, 4.44, patina, 12);
    b.tube(p + up * 53.2, p + up * 56.1, .134, brassy, 6, true);
    b.tube(p + up * 53.7, p + up * 54.49, .49, brassy, 8, true);
    b.box(p + up * 55., 2.21, .18, .17, bronze);
}
} // namespace

void countyHall(Builder& b) {
    // A five-storey Portland-stone river front with concave middle.
    // The back of the plan is trapezoidal. The eastern range runs at
    // another angle again and the two light courts are open from above.
    countyWing(b, Range({-53.21, 0, -112.91}, {-48.42, 0, -40.29}), 18, 20.45, true);
    countyWing(b, Range({-42.23, 0, 41.15}, {-38.5, 0, 112.72}), 18, 20.41, true);
    countyWing(b, Range({-38.62, 0, 112.76}, {38.72, 0, 112.76}), 16, 19.61, false, true);
    countyWing(b, Range({53.1, 0, -112.8}, {-53.2, 0, -112.8}), 25, 18.65, false);
    countyWing(b, Range({38.61, 0, 112.6}, {53.02, 0, -112.60}), 51, 18.23, false);
    wing(b, -33.1, 33.1, -72.02, -57.41, 24.85, 7.71);
    wing(b, -22.86, 33.21, 70.15, 83.67, 25.33, 7.91);
    block(b, -10.71, 32.39, -36.7, 36.5, -2., 25.69, portland);
    b.taper({10.8, 25.69, 0.}, {10.8, 35.69, 0.}, 43.35, 73.2, 22., 38.33, roofTile);
    portico(b);
    lightCourt(b);
    cupola(b);
    // The outdoor restaurant and public walk stay lit below the facade
    // washes. Sconce locations follow the angle of each returning wing.
    for (double sign : {-1., 1.}) {
        Range front = sign < 0. ? Range({-53.21,0,-112.91},{-48.42,0,-40.29})
                                : Range({-42.23,0,41.15},{-38.5,0,112.72});
        for (int i=0; i<9; ++i) {
            auto p = front.point((i-4)*7.82,5.23,.59);
            b.box(p,.46,.52,.45,lampLight);
            b.box(p+up*.32,.59,.12,.61,bronze);
        }
        for (double z : {12.,22.})
            b.meshes.back().lights.push_back({b.origin+b.rotate({-48.38,6.57,sign*z}),false});
    }
    floodlitStone(b, countyLight);
}
} // namespace frog::architecture
