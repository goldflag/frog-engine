#include "moon.hpp"
#include <algorithm>

namespace frog {
namespace {
Vec3 aroundZ(Vec3 v, double a) {
    double c=std::cos(a), s=std::sin(a);
    return {c*v.x-s*v.y, s*v.x+c*v.y, v.z};
}

double angle(double degrees) {
    return rad * std::remainder(degrees,360.);
}

// A short periodic solution for position only. The angular amplitudes
// below are degrees, and the range amplitudes are km. See Meeus, ch. 47.
Vec3 lunarPosition(double t) {
    double l = angle(218.31665 + t*(481267.88123 - .001579*t));
    double d = angle(297.85019 + t*(445267.1114 - .001882*t));
    double s = angle(357.52911 + t*(35999.0503 - .000154*t));
    double m = angle(134.9634 + t*(477198.86751 + .008741*t));
    double f = angle(93.2721 + t*(483202.0175 - .003654*t));
    double e = 1. - t*(.002516 + .0000074*t);
    double a=2*d-m, b=2*d+m, c=2*(d-m);

    double longitude =
        6.28877*std::sin(m) + 1.27403*std::sin(a) + .65831*std::sin(2*d)
        + .21362*std::sin(2*m) - .11433*std::sin(2*f) + .05879*std::sin(c)
        + .05332*std::sin(b) - .03472*std::sin(d) + .01533*std::sin(2*(d-f))
        - .01253*std::sin(m+2*f) + .01098*std::sin(m-2*f)
        + .01068*std::sin(a+2*d) + .01003*std::sin(3*m) + .00855*std::sin(2*a)
        - .00516*std::sin(d-m) + .00399*std::sin(2*(d+m)) + .00386*std::sin(4*d)
        + .00367*std::sin(a-2*m) - .00260*std::sin(a+2*f)
        + e*(-.18512*std::sin(s) + .05707*std::sin(a-s) + .04576*std::sin(2*d-s)
             - .04092*std::sin(s-m) - .03038*std::sin(s+m) - .00789*std::sin(a+s)
             - .00677*std::sin(2*d+s) + .00499*std::sin(d+s) + .00404*std::sin(b-s)
             - .00269*std::sin(s-2*m) + .00239*std::sin(c-s))
        + .00396*std::sin(angle(119.75+131.849*t)) + .00196*std::sin(l-f);

    double latitude =
        5.12812*std::sin(f) + .28060*std::sin(m+f) + .27769*std::sin(m-f)
        + .17324*std::sin(2*d-f) + .05541*std::sin(a+f) + .04627*std::sin(a-f)
        + .03257*std::sin(2*d+f) + .01720*std::sin(2*m+f) + .00927*std::sin(b-f)
        + .00882*std::sin(2*m-f) + .00432*std::sin(c-f) + .00420*std::sin(b+f)
        + .00183*std::sin(a+2*d-f) - .00175*std::sin(3*f)
        + e*(.00822*std::sin(2*d-s-f) - .00336*std::sin(2*d+s-f)
             + .00246*std::sin(a-s+f) + .00221*std::sin(2*d-s+f)
             + .00206*std::sin(a-s-f) - .00187*std::sin(s-m-f) - .00179*std::sin(s+f))
        - .00224*std::sin(l) + .00038*std::sin(angle(313.45+481266.484*t));

    double km = 385000.56 - 20905.36*std::cos(m) - 3699.11*std::cos(a)
        - 2955.97*std::cos(2*d) - 569.93*std::cos(2*m) + 246.16*std::cos(c)
        - 170.73*std::cos(b) + 108.74*std::cos(d) + 79.66*std::cos(m-2*f)
        - 34.78*std::cos(a+2*d) - 23.21*std::cos(3*m) - 21.64*std::cos(2*a)
        + e*(48.89*std::cos(s) - 152.14*std::cos(a-s) - 204.59*std::cos(2*d-s)
             - 129.62*std::cos(s-m) + 104.76*std::cos(s+m) + 24.21*std::cos(a+s)
             + 30.82*std::cos(2*d+s));

    double lon = l + longitude*rad, lat = latitude*rad;
    double tilt = angle(23.43929 - .0130042*t);
    double x = std::cos(lon)*std::cos(lat), y = std::sin(lon)*std::cos(lat), z = std::sin(lat);
    return Vec3{x,y*std::cos(tilt)-z*std::sin(tilt),y*std::sin(tilt)+z*std::cos(tilt)}*(1000.*km);
}
} // namespace

Vec3 toJ2000(Vec3 v, double epoch) {
    // Inverse IAU 1976 precession, from mean equator of date.
    double t = epoch / 36525.;
    double secular = t * rad / 3600.;
    double first = (2306.2181 + t*(.30188 + .017998*t)) * secular;
    double last = (2306.2181 + t*(1.09468 + .018203*t)) * secular;
    double y = (2004.3109 - t*(.42665 + .041833*t)) * secular;
    v = aroundZ(v,-last);
    return aroundZ({std::cos(y)*v.x + std::sin(y)*v.z, v.y, std::cos(y)*v.z - std::sin(y)*v.x}, -first);
}

LunarPose lunarPose(double epoch) {
    // Fixed TT-UTC approximation for contemporary imagery. Light travel
    // time from the Moon is about 1.3 s. The pole and prime meridian are
    // the IAU Moon model from NAIF PCK 00011, including optical libration.
    double day = epoch + (69.184 - 1.3) / 86400.;
    double t = day/36525.;
    double ra = 269.9949 + .0031*t, dec = 66.5392 + .0130*t;
    double spin = 38.3213 + day*(13.17635815 - 1.4e-12*day);
    struct Rotation { double offset, rate, ra, dec, spin; };
    constexpr Rotation terms[] = {
        {125.045,-.0529921,-3.8787,1.5419,3.561},
        {250.089,-.1059842,-.1204,.0239,.1208},
        {260.008,13.0120009,.0700,-.0278,-.0642},
        {176.625,13.3407154,-.0172,.0068,.0158},
        {357.529,.9856003,0.,0.,.0252},
        {311.589,26.4057084,.0072,-.0029,-.0066},
        {134.963,13.064993,0.,.0009,-.0047},
        {276.617,.3287146,0.,0.,-.0046},
        {34.226,1.7484877,0.,0.,.0028},
        {15.134,-.1589763,-.0052,.0008,.0052},
        {119.743,.0036096,0.,0.,.0040},
        {239.961,.1643573,0.,0.,.0019},
        {25.053,12.9590088,.0043,-.0009,-.0044}
    };
    for (auto term:terms) {
        double a=angle(term.offset + term.rate*day);
        ra+=term.ra*std::sin(a);
        dec+=term.dec*std::cos(a);
        spin+=term.spin*std::sin(a);
    }
    Tangent orientation=tangent({dec,ra,0.});
    Vec3 prime = orientation.east*std::cos(angle(spin)) - orientation.south*std::sin(angle(spin));
    return {toJ2000(lunarPosition(t),day),prime,orientation.up};
}
void placeSky(Frame& frame, double epoch, double sidereal, const Tangent& basis) {
    auto celestial = [&](Vec3 local) {return toJ2000(aroundZ(local,sidereal),epoch);};
    auto pack = [](Vec3 p,double w=0.){return Float4{float(p.x),float(p.y),float(p.z),float(w)};};
    Tangent sky{celestial(basis.east),celestial(basis.up),celestial(basis.south)};
    frame.catalogEast=pack(sky.east);
    frame.catalogUp=pack(sky.up);
    frame.catalogSouth=pack(sky.south);
    // Parallax approaches a degree at the horizon. Subtract the observer
    // before reducing the direction and angular size to float precision.
    LunarPose model=lunarPose(epoch);
    Vec3 offset = sky.local(model.center) - Vec3{0.,radius + frame.eye.y,0.};
    Vec3 direction=unit(offset);
    double distance=length(offset);
    frame.moon=pack(direction,std::asin(1737400./distance));

    // Solar phase angle at the Moon. Preserve the projected shape at
    // conjunction by accounting for the finite distance of the Sun.
    Vec3 sun{frame.sun.x,frame.sun.y,frame.sun.z};
    Vec3 toSun=unit(sun*(149597870700./frame.celestial.x) - sky.local(model.center));
    double cosine=std::clamp(-dot(toSun,direction),-1.,1.);
    double phase=.5+.5*cosine;
    double degrees=std::acos(cosine)/rad;
    double square=degrees*degrees;
    double strength=std::pow(10.,-.4*(.026*degrees+4.e-9*square*square)) *
                    std::pow(384400000./distance,2.);
    frame.moonPrime=pack(sky.local(model.prime),phase);
    frame.moonPole=pack(sky.local(model.pole),strength);

    // The night camera compresses the daylight-to-moonlight range.
    // Wait until the local solar column is dark before reusing the
    // directional shadow and weather maps. Shift the onset at altitude
    // to follow the depressed horizon and fade out the gain in orbit.
    double h = std::max(0.,double(frame.eye.y));
    double dip = std::sqrt(h*(2.*radius + h))/(radius+h);
    double dusk = 1. - smooth(-.205,-.092,sun.y+dip);
    double rise = smooth(-.083,-.011,direction.y);
    double gain = .051*dusk*rise*(1.-smooth(23000.,82000.,h));
    frame.celestial.z = float(strength*gain*smooth(.002,.014,strength));
}
} // namespace frog
