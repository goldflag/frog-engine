#include "world_flight.hpp"
#include <algorithm>
#include <array>
#include <stdexcept>

namespace frog {
void Conditions::apply(Frame& f,double seconds) const {
    auto a=start.value_or(weatherState(from));
    auto b=observation.value_or(weatherState(to));
    float t = float(fraction);
    auto mix=[t](Float4 u,Float4 v){
        return Float4{std::lerp(u.x,v.x,t),std::lerp(u.y,v.y,t),std::lerp(u.z,v.z,t),std::lerp(u.w,v.w,t)};
    };
    auto layer=mix(a.layer,b.layer);
    // Fade a new low bank in at its actual altitude. A zero-coverage
    // endpoint carries no altitude and should not pull it down to sea level.
    if (!a.scud.x)
        a.scud = {0.f,b.scud.y,b.scud.z,b.scud.w};
    if (!b.scud.x)
        b.scud = {0.f,a.scud.y,a.scud.z,a.scud.w};
    auto low = mix(a.scud,b.scud);
    if (low.x <= 0.f)
        low = {};
    else
        low.z = std::min(low.z, std::max(0.f, layer.y-low.y));
    f.advection=offset;
    applyWeather(f,WeatherState{layer,mix(a.wind,b.wind),std::lerp(a.snowfall,b.snowfall,t),
                                std::lerp(a.thunder,b.thunder,t),low},seconds);
}

namespace {
struct Shot {
    double time;
    Geo eye;
    Vec3 lens; // unwrapped compass course, pitch and vertical field in degrees
};
constexpr Shot manhattan[]{
    {0,{40.703,-74.030,265},{57,-5,49}},
    {7,{40.7074,-74.0246,227},{70,-3,54}},
    {14,{40.7123,-74.0214,208},{98,1,63}},
    {21,{40.7174,-74.0182,306},{117,-8,56}},
    {30,{40.7255,-74.0135,432},{53,-11,51}},
    {40,{40.7369,-74.0016,493},{41,-12,49}},
    {48,{40.7441,-73.9907,433},{37,-12,58}},
    {55,{40.7451,-73.9853,352},{1,-8,61}},
    {63,{40.7481,-73.9805,332},{-56,-6,57}},
    {72,{40.7565,-73.976,480},{-39,-12,53}},
    {82,{40.7649,-73.9703,544},{-74,-16,52}},
    {92,{40.7669,-73.978,502},{-153,-13,50}}
};
constexpr Shot london[]{
    {0,{51.4965,-.1172,195},{313,-12,53}},
    {7,{51.5001,-.1206,116},{292,-8,63}},
    {13,{51.5022,-.1226,141},{416,-12,61}},
    {18,{51.505,-.1228,180},{410,-11,57}},
    {25,{51.5083,-.1122,254},{438,-12,52}},
    {34,{51.5091,-.1008,206},{387,-13,52}},
    {44,{51.5076,-.0888,168},{464,-7,58}},
    {52,{51.5059,-.080,113},{460,-12,54}},
    {60,{51.5041,-.0723,100},{422,-4,61}},
    {67,{51.5041,-.0657,185},{340,-14,52}},
    {77,{51.5094,-.0639,275},{267,-9,49}},
    {88,{51.5148,-.0746,369},{251,-30,51}}
};
constexpr Shot paris[]{
    {0,{48.851,2.286,379},{36,-14,53}},
    {9,{48.8547,2.2897,237},{41,-9,55}},
    {17,{48.8581,2.2891,185},{86,1,58}},
    {25,{48.8616,2.2945,210},{168,0,65}},
    {33,{48.8631,2.3017,253},{127,-15,58}},
    {43,{48.8631,2.314,179},{87,-11,54}},
    {55,{48.8621,2.3309,158},{110,-12,52}},
    {63,{48.8585,2.3385,128},{117,-9,52}},
    {73,{48.8527,2.3478,151},{91,-12,55}},
    {83,{48.8507,2.3567,216},{22,-15,55}},
    {93,{48.8575,2.3592,358},{-66,-15,49}}
};
constexpr Shot tokyo[]{
    {0,{35.6826,139.6812,408},{53,-14,53}},
    {10,{35.6879,139.6885,276},{72,-10,60}},
    {19,{35.6887,139.698,308},{132,-14,55}},
    {31,{35.6768,139.7031,376},{171,-14,51}},
    {43,{35.6621,139.6986,334},{132,-10,51}},
    {55,{35.6578,139.7143,394},{87,-13,49}},
    {67,{35.6551,139.7338,310},{62,-9,54}},
    {74,{35.6550,139.7422,221},{20,-4.5,56}},
    {81,{35.6576,139.7484,215},{-46,-2,62}},
    {91,{35.667,139.7528,399},{-10,-12,51}},
    {102,{35.678,139.7572,386},{46,-13,51}}
};
// Follow the light west across the Bernese Alps, bank across the divide,
// enter the cloud bank over Lombardy, then emerge over the towers of Milan.
constexpr Shot front[]{
    {0,{46.57,7.99,5400},{303,-4,51}},
    {7,{46.574,7.967,5090},{310,-7,55}},
    {14,{46.594,7.953,5310},{374,-10,59}},
    {23,{46.541,8.142,7450},{481,-16,64}},
    {33,{46.136,8.411,8580},{506,-17,63}},
    {40,{45.843,8.653,6310},{496,-14,60}},
    {48,{45.599,9.019,3180},{501,-16,58}},
    {54,{45.519,9.125,1420},{502,-15,58}},
    {60,{45.4918,9.1501,560},{518,-15,54}},
    {67,{45.4815,9.1512,331},{501,-10,55}},
    {75,{45.4763,9.165,334},{435,-10,56}},
    {85,{45.48,9.185,272},{415,-11,53}},
    {95,{45.486,9.1972,274},{349,-12,54}}
};
// Begin off Honopu, descend along the surf line, then turn back in
// open water to approach the high valleys under the afternoon sun.
constexpr Shot kauai[]{
    {0,{22.1753278,-159.6628722,506.58},{184.54,-28.88,69}},
    {8,{22.17386,-159.6660,408},{202,-24,61}},
    {16,{22.1715,-159.66996,262},{221,-19,55}},
    {24,{22.1690,-159.6745,149},{228,-10.4,50}},
    {34,{22.16756,-159.6806,84},{222,-5.2,47}},
    {43,{22.16636,-159.68643,101},{179,-5.4,52}},
    {51,{22.1670,-159.6903,163},{128,-4,56}},
    {60,{22.1702,-159.68998,235},{95,-4.3,52}},
    {73,{22.17213,-159.68015,306},{82,-7,46}},
    {85,{22.1745,-159.66938,304},{74,-8,52}},
    {96,{22.1789,-159.65934,265},{91,-5,51}},
    {106,{22.1826,-159.65093,331},{122,-6,57}},
    {115,{22.1813,-159.6442,464},{140,-8,61}},
    {126,{22.1746,-159.638,728},{158,-15,61}},
    {136,{22.1677,-159.6384,1031},{200,-17,58}},
    {148,{22.1634,-159.6472,1294},{258,-22,53}},
    {159,{22.1654,-159.655,1489},{304,-24,49}},
    {172,{22.1723,-159.6594,1672},{354,-31,54}},
    {190,{22.1830,-159.6463,1860},{440,-28,56}}
};
constexpr Chapter kauaiStops[]{{0,"Honopu Beach"},{24,"Beneath the cliffs"},{51,"Turn offshore"},
                                {85,"Kalalau Beach"},{115,"Kalalau Valley"},{148,"Above the ridges"},
                                {172,"Na Pali at sunset"}};
constexpr Chapter nyStops[]{{0,"New York Harbor"},{14,"One World Trade Center"},{30,"Hudson River"},{48,"Empire State Building"},{63,"Midtown"},{82,"Central Park"}};
constexpr Chapter londonStops[]{{0,"Westminster"},{13,"London Eye"},{34,"St Paul's Cathedral"},{44,"London Bridge"},{52,"Tower Bridge"},{77,"City of London"}};
constexpr Chapter parisStops[]{{0,"Champ de Mars"},{17,"Eiffel Tower"},{33,"Pont de l'Alma"},{55,"Louvre"},{73,"Ile de la Cite"}};
constexpr Chapter tokyoStops[]{{0,"Shinjuku"},{19,"Tokyo skyline"},{43,"Shibuya"},{67,"Minato"},{74,"Tokyo Tower"},{91,"Imperial Palace"}};
constexpr Chapter frontStops[]{{0,"Alpine sunset"},{23,"Across the divide"},{40,"Lago Maggiore"},{48,"Through the clouds"},{60,"Rain over Milan"},{75,"Porta Nuova"}};

// Each interval ends in a globe crossing to the next destination. Keeping
// endpoints level for an instant prevents a velocity snap at camera handoff.
struct Leg {
    Chapter stop;
    int view;
    double begin, duration;
};
constexpr Leg legs[]{
    {{0,"New York Harbor"},10,0,22},
    {{32,"Westminster to Tower Bridge"},11,29,28},
    {{71,"Paris at golden hour"},12,1,26},
    {{108,"Alpine sunset to Milan"},14,0,76},
    {{198,"Tokyo at dusk"},13,57,28},
    {{240,"San Francisco"},0,22,18}
};
constexpr auto stops=[]{
    std::array<Chapter,std::size(legs)> result{};
    for(size_t i=0;i<result.size();i++)result[i]=legs[i].stop;
    return result;
}();

Camera sample(std::span<const Shot> path,double seconds){
    auto last=path.back();
    if(seconds>last.time){
        // Orbit slowly around a point ahead of the last key. The zero
        // initial speed matches the stationary endpoint of the spline.
        double dt=seconds-last.time;
        double angle=rad*1.55*(dt-4.*(1.-std::exp(-dt*.25)));
        const double yaw=last.lens.x*rad;
        double r=1100.;
        last.eye.lat+=r*(std::cos(yaw)-std::cos(yaw+angle))/(rad*radius);
        last.eye.lon+=r*(std::sin(yaw)-std::sin(yaw+angle))/(rad*radius*std::cos(last.eye.lat*rad));
        last.lens.x+=angle/rad;
        return {position(last.eye.lat,last.eye.lon,last.eye.alt),last.lens.x*rad,last.lens.y*rad,last.lens.z*rad};
    }
    size_t i=0;
    while(i+2<path.size() && path[i+1].time<seconds)++i;
    auto a=path[i?i-1:0],b=path[i],c=path[i+1],d=path[std::min(i+2,path.size()-1)];
    double dt=c.time-b.time;
    double x=std::clamp((seconds-b.time)/dt,0.,1.);
    auto blend=[&](double w,double u,double v,double z){
        double m=dt*(v-w)/(c.time-a.time);
        double n=d.time==c.time?0.:dt*(z-u)/(d.time-b.time);
        return std::lerp(u,v,x*x*(3.-2.*x))+x*(1.-x)*((1.-x)*m-x*n);
    };
    auto loc=[&](double Geo::*v){return blend(a.eye.*v,b.eye.*v,c.eye.*v,d.eye.*v);};
    auto lens=[&](double Vec3::*v){return blend(a.lens.*v,b.lens.*v,c.lens.*v,d.lens.*v)*rad;};
    return {position(loc(&Geo::lat),loc(&Geo::lon),loc(&Geo::alt)),lens(&Vec3::x),lens(&Vec3::y),lens(&Vec3::z)};
}

WorldShot local(int view,double time){
    WorldShot shot{};
    double clock{};
    auto route=[&](auto& path,Weather w,double hour){
        shot.camera=sample(path,time);
        shot.sky={w,w};
        clock=hour;
    };
    switch(view){
    case 0:
        shot.camera=bayFlight(time);
        shot.sky={Weather::Fair,Weather::Fair};
        clock=16.75;
        break;
    case 10:route(manhattan,Weather::Broken,18.48);break;
    case 11:route(london,Weather::Broken,17.9);break;
    case 12:route(paris,Weather::Fair,18.92);break;
    case 13:route(tokyo,Weather::Fair,18.68+.72*smooth(35,100,time));break;
    case coastView:
        route(kauai,Weather::Fair,10.929+6.89*smooth(26.,184.,time));
        break;
    case frontView:
        route(front,Weather::Broken,19.85-.98*smooth(17.,63.,time));
        shot.sky={Weather::Broken,Weather::Rain,smooth(24,55,time)};
        break;
    default:throw std::invalid_argument("Unknown world flight");
    }
    shot.hour=clock-(geographic(shot.camera.eye).lon-centerLon)/15.;
    // Above the Italian lakes the ground moves hundreds of metres per
    // frame. Keep the arrival tiles warm through the opaque cloud deck.
    if(view==frontView && time>=47. && time<59.)
        shot.prefetch=sample(front,62.);
    return shot;
}

WorldShot crossing(WorldShot a,WorldShot b,double t){
    auto start=a.camera, finish=b.camera;
    Vec3 x=unit(start.eye), y=unit(finish.eye);
    double angle=std::acos(std::clamp(dot(x,y),-1.,1.));
    auto toward=unit(y-x*std::cos(angle));
    double high=std::clamp(angle*radius*1.16,300000.,16000000.);
    double climb=smooth(0.,.45,t),fall=smooth(.55,1.,t),turn=smooth(.24,.76,t);
    double logHeight=std::lerp(std::log(geographic(start.eye).alt),std::log(high),climb);
    double h=std::exp(std::lerp(logHeight,std::log(geographic(finish.eye).alt),fall));
    Vec3 radial=x*std::cos(angle*turn)+toward*std::sin(angle*turn);
    auto flight=[&](double from,double peak,double to){
        return std::lerp(std::lerp(from,peak,smooth(0.,.34,t)),to,smooth(.66,1.,t));
    };
    WorldShot s{};
    s.camera={radial*(radius+h),
              flight(std::remainder(start.yaw,360*rad),0.,std::remainder(finish.yaw,360*rad)),
              flight(start.pitch,-90*rad,finish.pitch),
              flight(start.fov,47.*rad,finish.fov)};
    s.hour=a.hour+turn*std::remainder(b.hour-a.hour,24.);
    s.sky={a.sky.closest(),b.sky.closest(),turn};
    s.prefetch=t<.31?start:finish;
    return s;
}
} // namespace

double chapterTime(int view,double seconds){
    if(view!=worldView)return seconds;
    return seconds-std::floor(seconds/worldFlightSeconds)*worldFlightSeconds;
}
std::span<const Chapter> chapters(int view){
    switch(view){
    case 0:return bayChapters;
    case 10:return nyStops;
    case 11:return londonStops;
    case 12:return parisStops;
    case 13:return tokyoStops;
    case frontView:return frontStops;
    case coastView:return kauaiStops;
    case worldView:return stops;
    default:return {};
    }
}
static WorldShot cameraPath(int view,double seconds){
    if(view!=worldView)return local(view,seconds);
    double t=chapterTime(view,seconds);
    size_t i=0;
    while(i+1<std::size(legs) && legs[i+1].stop.second<=t)++i;
    const auto& stage=legs[i];
    double elapsed=t-stage.stop.second;
    if(elapsed<=stage.duration){
        // Ease the first and last second into the intercontinental arcs.
        auto ease=[](double x){return x*x*(2.-x);};
        if(elapsed<1.)elapsed=ease(elapsed);
        if(stage.duration-elapsed<1.)elapsed=stage.duration-ease(stage.duration-elapsed);
        return local(stage.view,stage.begin+elapsed);
    }
    const auto& next=legs[(i+1)%std::size(legs)];
    double end=i+1<std::size(legs)?next.stop.second:worldFlightSeconds;
    return crossing(local(stage.view,stage.begin+stage.duration),local(next.view,next.begin),
                    (elapsed-stage.duration)/(end-stage.stop.second-stage.duration));
}
namespace {
// Analytic integral of a cubic smoothstep over a bounded interval. This
// keeps direct seeks identical to playback at any frame rate.
double integrated(double a,double b,double t){
    double x=std::clamp((t-a)/(b-a),0.,1.);
    return (b-a)*x*x*x*(1.-.5*x)+std::max(0.,t-b);
}
Vec3 wind(Weather w){
    Frame sample{};
    applyWeather(sample,w,0.);
    return {sample.wind.x,0.,sample.wind.y};
}
Vec3 distanceTravelled(int view,double t){
    const auto broken=wind(Weather::Broken),rain=wind(Weather::Rain);
    if(view==frontView)return broken*t+(rain-broken)*integrated(24.,55.,t);
    Vec3 offset=broken*t;
    for(size_t i=0;i<std::size(legs);++i){
        auto& here=legs[i];
        auto& next=legs[(i+1)%std::size(legs)];
        auto begin=here.stop.second;
        if(t<begin)break;
        if(here.view==frontView)
            offset=offset+(rain-broken)*integrated(begin+24.-here.begin,begin+55.-here.begin,t);
        auto end=i+1<std::size(legs)?next.stop.second:worldFlightSeconds;
        auto a=begin+here.duration;
        if(t<=a)continue;
        auto old=local(here.view,here.begin+here.duration).sky.closest();
        auto fresh=local(next.view,next.begin).sky.closest();
        offset=offset+(wind(fresh)-wind(old))*integrated(std::lerp(a,end,.24),std::lerp(a,end,.76),t);
    }
    return offset;
}
} // namespace
WorldShot worldFlight(int view,double seconds){
    auto shot=cameraPath(view,seconds);
    if(view==frontView || view==worldView){
        double t=chapterTime(view,seconds);
        Vec3 offset=distanceTravelled(view,t);
        if(view==worldView){
            static const Vec3 distancePerLoop=distanceTravelled(worldView,worldFlightSeconds);
            offset=offset+distancePerLoop*std::floor(seconds/worldFlightSeconds);
        }
        Frame f{};
        shot.sky.apply(f,seconds);
        shot.sky.offset={float(offset.x-seconds*f.wind.x),float(offset.z-seconds*f.wind.y),0,0};
    }
    return shot;
}
} // namespace frog
