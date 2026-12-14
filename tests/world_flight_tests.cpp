#include "flight.hpp"
#include "places.hpp"
#include "city_landmarks.hpp"
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <filesystem>

using namespace frog;
namespace {
void require(bool ok,const char* what){
    if(!ok) throw std::runtime_error(what);
}
Vec3 cloud(const Conditions& sky,double t){
    Frame f{};
    sky.apply(f,t);
    return {f.wind.x*t+f.advection.x,0.,f.wind.y*t+f.advection.y};
}
void paths(){
    constexpr double dt=1./24.;
    for(int view=firstCityView;view<=lastView;++view){
        auto stops=chapters(view);
        require(!stops.empty() && stops.front().second==0,"entry stop");
        auto previous=worldFlight(view,0.);
        double speed=0.,turn=0.,wind=0.;
        for(unsigned i=1;i<=24*(view==worldView?542:212);++i){
            double t=i*dt;
            auto next=worldFlight(view,t);
            auto& cam=next.camera;
            auto at=geographic(cam.eye);
            require(at.alt>=62 && at.alt<maxAltitude && std::isfinite(next.hour),"valid pose and clock");
            require(cam.fov>30*rad && cam.fov<80*rad && std::abs(cam.pitch)<90.01*rad,"lens limits");
            require(std::abs(dot(cam.right(),cam.forward()))<1.e-6,"orthogonal camera axes");
            double angular=length(cam.forward()-previous.camera.forward())/dt;
            double v=length(cam.eye-previous.camera.eye)/dt;
            double flow=length(cloud(next.sky,t)-cloud(previous.sky,t-dt))/dt;
            if(angular>1.8 || flow>28 || (view<frontView && v>210)){
                std::fprintf(stderr,"view %d t %.3f speed %.1f turn %.1f cloud motion %.1f\n",view,t,v,angular,flow);
                throw std::runtime_error("camera or weather discontinuity");
            }
            speed=std::max(speed,v);
            turn=std::max(turn,angular);
            wind=std::max(wind,flow);
            previous=next;
        }
        std::printf("Flight %d, peak %.1f m/s, %.1f deg/s, wind %.1f m/s\n",view,speed,turn/rad,wind);
        Flight f({},view);
        for(auto stop:stops.subspan(1)){
            f.chapter(true);
            require(f.time==stop.second && f.autoplay,"next chapter");
            auto seek=worldFlight(view,stop.second);
            require(length(f.cam.eye-seek.camera.eye)<1.e-6,"chapter equals seek");
            require(std::abs(std::remainder(f.hour-seek.hour,24.))<1.e-6,"solar hour");
        }
        f.toggleAutoplay();
        f.chapter(true);
        require(f.time==0 && f.paused,"paused wrap");
        f.tick(.25,{},false);
        require(f.worldTime==0,"frozen weather");
    }
    auto initial=worldFlight(worldView,0.);
    require(length(worldFlight(worldView,worldFlightSeconds).camera.eye-initial.camera.eye)<1.e-6,"loop position");
    require(worldFlight(worldView,28.).prefetch.has_value(),"prefetch crossing");
    auto coast=worldFlight(coastView,0.);
    auto napali=geographic(coast.camera.eye);
    require(std::abs(napali.lat-22.1753278)<1.e-7 && std::abs(napali.lon+159.6628722)<1.e-7 &&
            std::abs(napali.alt-506.58)<.01,"coastal photo position");
    require(worldFlight(frontView,70.).sky.closest()==Weather::Rain,"storm arrival");
    require(worldFlight(frontView,0.).sky.closest()==Weather::Broken,"high clouds");
}
void interactiveWeather(){
    Flight flight({},worldView,123.5);
    flight.setLocalTime(9.2);
    auto now=flight.hour;
    flight.setWeather(Weather::Storm);
    auto position=cloud(flight.sky,flight.worldTime);
    for(int i=0;i<480;i++){
        if(i==20 || i==70 || i==110 || i==130)flight.cycleWeather();
        flight.tick(1./60,{},false);
        auto p=cloud(flight.sky,flight.worldTime);
        require(length(p-position)<.5,"switch weather without sliding kilometres");
        position=p;
        require(flight.hour==now,"manual sun overrides scripted time");
    }
    flight.toggleAutoplay();
    position=cloud(flight.sky,flight.worldTime);
    flight.cycleWeather();
    for(int i=0;i<170;++i)flight.tick(1./60,{},false);
    require(length(cloud(flight.sky,flight.worldTime)-position)<.01,"paused advection");
}
void models(const std::filesystem::path& data){
    Places places(data);
    size_t total=0;
    for(const auto& pin:cityLandmarks()){
        auto mesh=makeLandmark(pin);
        require(!mesh.indices.empty() && mesh.indices.size()%3==0 && mesh.name==pin.name,"named mesh");
        double top=-1.,bottom=1e5;
        for(const auto& v:mesh.vertices){
            auto n=length({v.nx,v.ny,v.nz});
            require(std::isfinite(v.x+v.y+v.z+v.u+v.v) && std::abs(n-1.)<.001,"finite positions and normals");
            top=std::max(top,double(v.y));
            bottom=std::min(bottom,double(v.y));
        }
        require(top>pin.at.alt*.8 && top<pin.at.alt*1.2 && bottom<30,"landmark elevation");
        for(size_t i=0;i<mesh.indices.size();i+=3){
            auto p=[&](size_t j){
                auto v=mesh.vertices.at(mesh.indices[i+j]);
                return Vec3{v.x,v.y,v.z};
            };
            auto a=p(1)-p(0),b=p(2)-p(0);
            auto n=Vec3{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
            if(length(n)<1.e-8){
                std::fprintf(stderr,"%s, degenerate triangle %zu\n",mesh.name.data(),i/3);
                throw std::runtime_error("landmark triangles");
            }
        }
        places.edit(pin.name);
        require(places.current() && places.current()->name==pin.name,"landmark search");
        total+=mesh.indices.size()/3;
    }
    std::printf("%zu named landmarks, %zu triangles\n",cityLandmarks().size(),total);
}
} // namespace
int main(int argc,char** argv){
    try {
        paths();
        interactiveWeather();
        models(argc>1?argv[1]:"data");
    }catch(const std::exception& e){
        std::fprintf(stderr,"%s\n",e.what());
        return 1;
    }
}
