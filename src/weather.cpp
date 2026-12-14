#include "weather.hpp"
#include <algorithm>
#include <stdexcept>

namespace frog {
namespace {
constexpr double flashInterval=11.75;
struct Preset {
    std::string_view name;
    // Fraction of the sky, cloud base and thickness in metres, mist extinction per kilometre.
    Float4 layer;
    // East and south velocities (m/s), precipitation intensity and the scene clock in seconds.
    Float4 wind;
    float snow{},thunder{};
    Float4 scud{};
};

constexpr Preset conditions[] = {
    {"clear", {0.f, 2000, 1350, 0.f}, {3.f, .5f, 0.f, 0.f}},
    {"fair", {.25f, 1650, 1520, .004f}, {8.f, 2.f, 0.f, 0.f}},
    {"broken", {.56f, 1680, 2400, .009f}, {12.f, 4.f, 0.f, 0.f}},
    {"overcast", {.88f, 1140, 1980, .005f}, {14.f, 5.f, 0.f, 0.f}, 0.f, 0.f, {.28f,590,470,.47f}},
    {"rain", {.95f, 850, 2600, .208f}, {12.f, 8.f, .60f, 0.f}, 0.f, 0.f, {.53f,280,530,.82f}},
    {"storm", {.95f, 1150, 8820, .23f}, {23.f, 9.f, 1.f, 0.f}, 0.f, 1.f, {.57f,370,690,1.16f}},
    {"fog", {.72f, 1150, 780, 1.23f}, {2.f, 1.f, 0.f, 0.f}},
    {"snow", {.87f, 1130, 2780, .29f}, {3.f, -1.7f, 0.f, 0.f}, .81f, 0.f, {.36f,520,490,.66f}},
    {"cumulus", {.57f, 1270, 8230, .006f}, {7.f, -4.f, 0.f, 0.f}},
    {"front", {.72f, 1780, 3640, .017f}, {17.f, 5.f, 0.f, 0.f}, 0.f, 0.f, {.53f,690,805,1.35f}},
    {"showers", {.74f, 1250, 5160, .086f}, {11.f, 8.f, .42f, 0.f}, 0.f, 0.f, {.38f,540,540,.88f}},
};
static_assert(std::size(conditions) == size_t(Weather::Count));

const Preset& preset(Weather which) {
    size_t index = size_t(which);
    return conditions[index < std::size(conditions) ? index : 0];
}
} // namespace

std::string_view weatherName(Weather which) {
    return preset(which).name;
}

Wind Wind::from(double degrees, double speed) {
    if (!(degrees >= 0. && degrees <= 360. && speed >= 0. && speed <= 120.))
        throw std::runtime_error("Use --wind with a bearing from 0 to 360 degrees and a speed from 0 to 120 m/s");
    double angle = degrees * rad;
    return {float(-speed * std::sin(angle)), float(speed * std::cos(angle))};
}
void Wind::apply(Frame& frame) const {
    frame.wind.x = east;
    frame.wind.y = south;
    // Overrides never use the correction due to preset wind changes.
    frame.advection.x = frame.advection.y = 0.f;
}

WeatherState weatherState(Weather which) {
    const auto& p = preset(which);
    return {p.layer,p.wind,p.snow,p.thunder,p.scud};
}
WeatherState weatherState(const Frame& frame) {
    return {frame.weather,frame.wind,frame.advection.z,frame.advection.w,frame.scud};
}
void applyWeather(Frame& frame, const WeatherState& state, double seconds) {
    frame.weather=state.layer;
    frame.scud=state.scud;
    frame.wind=state.wind;
    frame.wind.w=float(seconds);
    frame.advection.z=state.snowfall;
    frame.advection.w=state.thunder;
}
void applyWeather(Frame& frame, Weather which, double seconds) {
    applyWeather(frame,weatherState(which),seconds);
}
void stormLight(Frame& f,double seconds) {
    f.lightning={};
    float thunder=f.advection.w*f.stream.w;
    if(thunder<=0 || f.eye.y>15000)return;
    // One compact discharge per interval. The first cycle places a
    // visible event at four seconds for reproducible weather recordings.
    auto cycle=std::floor(seconds/flashInterval);
    auto random=[cycle](double n) {
        double a=std::sin((cycle+n)*127.1)*43758.545;
        return a-std::floor(a);
    };
    double phase=seconds-cycle*flashInterval-(cycle==0?4.:2.+random(1.)*6.);
    if(phase<-.16 || phase>1.25)return;
    double pulse=smooth(-.16,0.,phase)*(1.-smooth(.0,1.25,phase))*std::exp(-3.7*std::max(.0,phase));
    auto geo=geographic(f.camera);
    // Stationary source in a spherical grid, independent of the camera's
    // heading. Intersecting rays can meet a building before the channel.
    double cell=.123;
    double lat=std::round(geo.lat/cell)*cell;
    double width=360./std::max(1.,std::round(360.*std::cos(lat*rad)/cell));
    double lon=std::round(geo.lon/width)*width;
    lat=std::clamp(lat+(random(.21)-.5)*cell*.81,-89.99,89.99);
    lon+=(random(.34)-.5)*width*.81;
    double x=std::remainder(lon-geo.lon,360.)*radius*std::cos(geo.lat*rad)*rad;
    double z=(geo.lat-lat)*radius*rad;
    f.lightning={float(x),f.weather.y+f.weather.z*.27f,float(z),float(pulse)*thunder};
}

namespace {
struct Discharge {
    uint32_t state;
    std::span<LightningSegment> output;
    unsigned count{};

    double sample() {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return double(state >> 8) / 16777216.;
    }
    // Sample the whole path before emitting forks, so each branch starts
    // on its parent's actual displaced channel even on a pitched leader.
    template<size_t segments>
    void strike(Vec3 a, Vec3 b, double current, unsigned forks) {
        static_assert((segments & (segments - 1)) == 0);
        std::array<Vec3,segments+1> path{};
        path.front()=a;
        path.back()=b;
        double reach=length(b-a);
        for (size_t half=segments/2; half; half/=2) {
            double width = reach * double(half)/segments * (.58+.18*sample());
            for (size_t j=half;j<segments;j+=2*half) {
                Vec3 mid=(path[j-half]+path[j+half])*.5;
                Vec3 displacement{sample()-.5,.46*(sample()-.5),sample()-.5};
                path[j]=mid+displacement*width;
            }
        }
        auto tip=[&](size_t i) {
            auto p=path[i];
            double t=double(i)/segments;
            double power=segments==256 ? 1.-.18*t : 1.-.96*t*t;
            return Float4{float(p.x),float(p.y),float(p.z),float(current*power)};
        };
        for (size_t i=0;i<segments && count<output.size();++i)
            output[count++]={tip(i),tip(i+1)};
        if constexpr (segments >= 64) {
            for (unsigned i=0;i<forks && count<output.size();++i) {
                size_t index = 1 + size_t((segments-2) * (.08+.87*(i+sample())/forks));
                Vec3 p=path[index];
                double distance = reach * (.063 + .31*sample());
                double angle = 360.*rad*sample();
                Vec3 q=p+Vec3{std::cos(angle),.39-1.78*sample(),std::sin(angle)}*distance;
                double strength = current * (.032 + .175*sample());
                if (segments==256 && i==forks/2) {
                    // A secondary return channel can reach ground.
                    q.y=-12.;
                    strength=.46*current;
                }
                if constexpr (segments==256)
                    strike<64>(p,q,strength,2);
                else
                    strike<16>(p,q,strength,0);
            }
        }
    }
};
} // namespace

unsigned lightningPath(Frame& f, std::span<LightningSegment> output) {
    f.flashCenters={};
    if (f.lightning.w <= .0001f || output.empty())
        return 0;
    uint32_t cycle=uint32_t(std::fmod(std::abs(std::floor(double(f.wind.w)/flashInterval)),4294967296.));
    Discharge discharge{(cycle*0x4d9f9b79u + 0x7c68f45bu)|1u,output};
    Vec3 top{f.lightning.x,f.lightning.y,f.lightning.z};
    Vec3 ground{top.x+(.5-discharge.sample())*739.,-12.,top.z+(.5-discharge.sample())*739.};
    discharge.strike<256>(top,ground,1.,14);
    // Sample the actual path from the ground to the bottom of the main
    // deck. The rain and cloud around this path diffuse its radiance.
    if (discharge.count >= 256) {
        for (unsigned i = 0; i < f.flashCenters.size(); ++i)
            f.flashCenters[i] = output[237 - i*33].start;
    }
    return discharge.count;
}
} // namespace frog
