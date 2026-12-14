#include "observations.hpp"
#include "flight.hpp"
#include <iostream>
#include <stdexcept>
using namespace frog;
namespace {
void check(bool pass,const char* message) {
    if(!pass)throw std::runtime_error(message);
}
ObservationSet parse(std::string_view text) {
    return readObservations({reinterpret_cast<const uint8_t*>(text.data()),text.size()});
}
void reports(){
    constexpr auto csv =
    "raw_text,station_id,observation_time,latitude,longitude,temp_c,wind_dir_degrees,wind_speed_kt,wind_gust_kt,visibility_statute_mi,wx_string,sky_cover,cloud_base_ft_agl,sky_cover,cloud_base_ft_agl,elevation_m\r\n"
    "\"A, test\"\"station\",TEST,2026-01-01T01:15:00.000Z,46.45,7.98,-5.1,090,10,18,0.8,-SN,FEW,800,BKN,3500,503\r\n"
    "old,TEST,2026-01-01T00:45:00Z,46.45,7.98,1.3,270,10,,6+,RA,OVC,600,,,503\n"
    "bad,BAD1,2024-02-30T11:15:00Z,12,33,1.2,50,5,,3,RA,OVC,900,,,8\n"
    "bad,BAD2,2024-02-29T11:15:00Z,NaN,33,1.2,50,5,,3,RA,OVC,900,,,8\n"
    "wind,Z999,2024-02-29T11:15:00Z,0,179.9983,12,180,26,46,4.1,+TSRA,OVC,1000,,,6\n"
    "calm,ZZZZ,2024-02-29T23:59:00Z,0,-179.991,22,0,0,,10+,,,,,,12\n"
    "fog,XZ01,2024-02-29T00:00:00Z,30,55,16,60,3,,1/2,FG,VV,100,,,12\n"
    "rain,LZZ1,2024-02-29T02:02:00Z,33,65,16,60,3,,1.5,-RA,OVC,900,,,12\n"
    "\"unclosed,TZ99,2024-02-29T00:00:00Z,30,55,16,60,3,,.5,FG,VV,100,,,12";
    auto list=parse(csv);
    check(list.size()==5,"valid, deduplicated observations");
    auto s=nearestObservation(list,{46.45,8.,3500});
    check(s && s->station=="TEST" && s->description==Weather::Snow,"latest, snow");
    check(s->temperature && std::abs(*s->temperature+5.1f)<.01f && s->state.wind.z==0 && s->state.snowfall>0,"snow intensity");
    check(std::abs(s->state.wind.x+5.1444f)<.001f && std::abs(s->state.wind.y)<.001f && s->gust>9,"knots and origin");
    check(std::abs(s->state.layer.y-1569.8f)<.1f,"MSL ceiling");
    check(s->state.scud.x == .17f && std::abs(s->state.scud.y - 746.84f) < .05f &&
              s->state.scud.y + s->state.scud.z <= s->state.layer.y, "lower FEW layer preserved");
    auto a=nearestObservation(list,{0,-179.999,14000});
    check(a && a->station=="Z999" && a->description==Weather::Storm && a->state.thunder==1 &&
        a->state.wind.z==1 && a->state.wind.y<-13,"date line thunderstorm");
    auto b=nearestObservation(list,{0,-179.991,0});
    check(b && b->description==Weather::Clear && b->state.layer.x==0 && b->state.wind.z==0,"CAVOK");
    auto c=nearestObservation(list,{30,55,0});
    check(c && c->description==Weather::Fog && c->state.layer.w>1,"fog");
    auto d=nearestObservation(list,{33,65,0});
    check(d && d->description==Weather::Rain && d->state.wind.z>0 && d->state.wind.z<.5f,"light rain");
    check(d->state.scud.x == 0.f,"no fabricated low layer in single-deck report");
    check(!nearestObservation(list,{0,0,0}),"outside coverage");
    check(parse("unknown,fields,only\nNY,1,2").empty(),"missing fields");
    std::array<uint8_t,28> bad{31,139,8};
    bad[27]=72;
    check(readObservations(bad).empty(),"reject gzip with impossible size");
    Flight f({});
    f.setWeather(s->description,true,s->state);
    Frame current{};
    f.sky.apply(current,12.);
    check(current.advection.z==s->state.snowfall && current.weather.y==s->state.layer.y &&
        current.wind.w==12,"override applies");
    f.setWeather(a->description,false,a->state);
    f.tick(1.25,{},false);
    f.sky.apply(current,21.);
    check(current.wind.z>.4 && current.wind.z<.6 && current.advection.z>0 && current.advection.w>.4,"rain snow crossfade");
    auto wet=current.wind.z;
    f.cycleWeather();
    f.sky.apply(current,21.);
    check(current.wind.z==wet && !f.observations,"no jump on manual override");
}
}
int main(int argc,char** argv){
    reports();
    if(argc==2) {
        WeatherFeed reader({},argv[1],false);
        reader.update(true);
        check(!reader.reports().empty(),"real station snapshot");
        for (Geo at:std::array<Geo,4>{{{51.5,-.12,0},{35.66,139.79,0},{37.8,-122.4,0},{40.73,-74,0}}}) {
            auto observation=nearestObservation(reader.reports(),at);
            if(!observation) continue;
            std::cout<<observation->station<<' '<<weatherName(observation->description)<<' '
                     <<observation->state.layer.y<<" m MSL\n";
        }
    }
    std::puts("Weather reports passed");
}
