#include "ephemeris.hpp"
#include "moon.hpp"
#include "camera_list.hpp"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
void require(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
template<class F>
void rejects(F run) {
    try {
        run();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error("Invalid date accepted");
}
void lunarChecks() {
    using namespace frog;
    // NASA SVS 5415, 2025 hourly geocentric position and libration.
    struct Reference {
        const char* utc;
        Vec3 direction;
        double km, east, north;
    };
    constexpr Reference samples[] = {
        {"2025-01-01T00:00:00Z",{.39849183,-.80630466,-.43712362},381744.,-4.627,6.051},
        {"2025-03-21T05:00:00Z",{-.23981504,-.85083153,-.46751947},399406.,-5.91,6.729},
        {"2025-06-19T05:00:00Z",{.99844030,.04200416,.03677801},371862.,-4.781,-1.242},
        {"2025-09-28T21:00:00Z",{-.11880881,-.87088606,-.47690873},402088.,-4.197,6.798},
        {"2025-12-31T23:00:00Z",{.40948988,.79818553,.44183469},361108.,-1.356,-6.55}
    };
    auto xyz=[](Float4 v) {return Vec3{v.x,v.y,v.z};};
    for (auto sample:samples) {
        auto track=utcInstant(sample.utc);
        auto pose=lunarPose(track.epoch);
        auto u=unit(pose.center);
        require(length(u-sample.direction)<.021*rad,"lunar equatorial coordinates");
        require(std::abs(length(pose.center)*.001-sample.km)<150.,"lunar distance");
        auto a=pose.prime,b=pose.pole;
        Vec3 east{b.y*a.z-b.z*a.y,b.z*a.x-b.x*a.z,b.x*a.y-b.y*a.x};
        require(std::abs(length(east)-1.)<1.e-10,"orthogonal lunar axes");
        require(std::abs(std::atan2(-dot(u,east),-dot(u,a))/rad-sample.east)<.021 &&
                    std::abs(std::asin(-dot(u,b))/rad-sample.north)<.012, "lunar libration");
        for(auto site:{Geo{37.8,-122.4,14.},Geo{-33.,151.,580.},Geo{89.9,179.,414000.}}) {
            Camera camera{};
            camera.eye=position(site.lat,site.lon,site.alt);
            Frame f=frameOf(camera,640,360,0.,track.referenceHour,1.f,0,&track);
            Tangent sky{xyz(f.catalogEast),xyz(f.catalogUp),xyz(f.catalogSouth)};
            auto observer=sky.up*(radius+site.alt);
            auto object=observer+sky.world(xyz(f.moon))*(1737400./std::sin(double(f.moon.w)));
            require(length(object-pose.center)<150.,"topocentric lunar parallax");
            require(length(sky.world(xyz(f.moonPole))-pose.pole)<1.e-6 &&
                        length(sky.world(xyz(f.moonPrime))-pose.prime)<1.e-6,"lunar orientation");
            require(f.moonPrime.w>=0. && f.moonPrime.w<=1. && f.moonPole.w>=0.,"lunar phase");
        }
    }
    // The earth-fixed sky and time advance together. The Moon rises
    // over the Bay in the northeast on the evening of November 5 PST.
    Camera c{};
    c.eye=position(37.819,-122.484,114.);
    auto full=utcInstant("2025-11-06T03:15:00Z");
    auto f=frameOf(c,480,270,0.,full.referenceHour,1.f,0,&full);
    require(f.moonPrime.w>.99 && f.moonPole.w>.88 && f.moon.y>.38 && f.moon.y<.40 &&
                f.moon.x>.89 && f.moon.z<0. && f.moon.w>.278*rad,"Moon over San Francisco");
    auto dark=utcInstant("2025-11-20T06:47:00Z");
    auto g=frameOf(c,480,270,0.,dark.referenceHour,1.f,0,&dark);
    require(g.moonPrime.w<.003 && g.moonPole.w<.001,"new Moon");
}
} // namespace
int main() {
    using namespace frog;
    lunarChecks();
    auto epoch=utcInstant("2000-01-01T12:00:00Z");
    require(epoch.epoch==0 && std::abs(epoch.declination+23.03)<.01, "J2000.0");
    require(std::abs(epoch.correction*60.+3.30)<.05, "equation of time");
    require(calendarDate("2000-02-29").epoch==59. && calendarDate("2000-03-01").epoch==60., "leap day");
    for(auto bad:{"","-001-01-10","2025-02-29","2100-02-29","1799-12-31","2026-03-1","2019-00-03","2019-13-01","2000/09/12","2010-04-31","2022-!0-01"})
        rejects([&]{ calendarDate(bad); });
    for(auto bad:{"2000-01-01T25:00:00Z","2001-01-01T00:00:60Z","2000-01-01T01:60:30Z","2000-01-01T00:00:00","2000-01-01 01:00:01Z"})
        rejects([&]{ utcInstant(bad); });
    auto june=calendarDate("2025-06-21"),dec=calendarDate("2025-12-21"),march=utcInstant("2025-03-20T09:01:00Z");
    require(june.declination>23.42 && dec.declination< -23.42 && std::abs(march.declination)<.01,"seasonal declination");
    require(dec.distance<.985 && june.distance>1.015,"earth orbit");
    auto morning=tangent({0.,centerLon,0.}).local(march.direction(6.));
    require(morning.x>.999 && std::abs(morning.y)<1.e-6,"equinox sunrise is due east");
    auto summer=tangent({67.,centerLon,0.}).local(june.direction(0.));
    auto winter=tangent({67.,centerLon,0.}).local(dec.direction(12.));
    require(summer.y>0 && winter.y<0,"midnight sun and polar night");
    auto a=utcInstant("2024-12-31T23:59:59Z"), b=utcInstant("2025-01-01T00:00:00Z");
    require(std::abs(b.epoch-a.epoch-1./86400.)<1.e-10 &&
            length(a.direction(a.referenceHour)-b.direction(b.referenceHour))<8.e-5,"UTC day rollover");
    require(utcInstant("1900-01-01T00:00:00Z").dayOfYear == 1. &&
            calendarDate("2000-02-29").dayOfYear == 60.5 && a.dayOfYear > 366.99 && b.dayOfYear == 1.,
            "fractional day of year through Gregorian rollovers");
    for(double lon:{0.,149.,-177.}) {
        Camera cam{};
        auto geo=Geo{35.,lon,10.};
        cam.eye=position(geo.lat,lon,geo.alt);
        auto f=frameOf(cam,320,240,12.,dec.referenceHour,1.f,0,&dec);
        auto sun=tangent(geo).world({f.sun.x,f.sun.y,f.sun.z});
        require(f.season.x == 355.5f && f.season.y == 1.f && f.season.z < -23.4f, "calendar propagation");
        require(length(sun-dec.direction(dec.referenceHour))<1.e-6,"one geocentric direction");
        require(std::abs(f.celestial.y*dec.distance*dec.distance-1.)<1.e-6,"inverse square law");
    }
    std::string dated="lat_deg,lon_deg,height_m,reference,yaw_deg,pitch_deg,vfov_deg,hour,world_s,weather,date\n";
    std::string pose="51,0,45,msl,180,15,51,12,0,clear,";
    std::istringstream views(dated+pose+"2025-06-21\n"+pose+"2025-12-21\n");
    auto cameras=readCameras(views);
    require(cameras.size()==2 && cameras[0].track->epoch==june.epoch && cameras[1].track->epoch==dec.epoch,"camera seasons");
    std::istringstream bad(dated+pose+"2025-02-29");
    rejects([&]{ readCameras(bad); });
    std::cout<<"Lunar orientation and parallax, seasonal light, orbital energy, UTC clocks and camera dates passed\n";
}
