#include "observations.hpp"
#include "flight.hpp"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <future>

namespace frog {
namespace fs=std::filesystem;
namespace {
using namespace std::chrono;
using Bytes=std::vector<uint8_t>;
struct Snapshot {
    ObservationSet reports;
    std::string_view name;
};
Bytes load(const fs::path& file) {
    std::ifstream stream(file,std::ios::binary|std::ios::ate);
    if(!stream)return {};
    auto length=stream.tellg();
    if(length<=0 || length>(16<<20))return {};
    Bytes bytes(static_cast<size_t>(length));
    stream.seekg(0);
    if(!stream.read(reinterpret_cast<char*>(bytes.data()),length)) return {};
    return bytes;
}
void save(const fs::path& file,const Bytes& bytes) {
    std::error_code error;
    fs::create_directories(file.parent_path(),error);
    if(error) return;
    auto tmp=file;
    tmp+="."+std::to_string(steady_clock::now().time_since_epoch().count())+".part";
    std::ofstream stream(tmp,std::ios::binary);
    if(!stream)return;
    stream.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));
    stream.close();
    if(stream)fs::rename(tmp,file,error);
    if(error||!stream)fs::remove(tmp,error);
}
ObservationSet recent(const Bytes& bytes) {
    auto reports=readObservations(bytes);
    auto now=system_clock::now();
    std::erase_if(reports,[now](const Observation& r){
        return r.time>now+minutes(15) || now-r.time>hours(3);
    });
    return reports;
}
} // namespace

struct WeatherFeed::Impl {
    fs::path cache,file;
    bool online{};
    std::atomic_bool cancelled{};
    Snapshot current{};
    const Observation* selected{};
    Vec3 last{};
    std::string label;
    bool checked{};
    steady_clock::time_point refresh{};
    std::future<Snapshot> worker;

    Snapshot fetch() {
        if(!file.empty())return {readObservations(load(file)),"REPLAY"};
        std::error_code error;
        auto stamp=fs::last_write_time(cache,error);
        auto age=error?hours(24):fs::file_time_type::clock::now()-stamp;
        Snapshot local{recent(load(cache)),"CACHED"};
        if(!online || (!local.reports.empty()&&age>=seconds(0)&&age<minutes(10)))return local;
        auto bytes=weather_io::download(cancelled);
        auto fresh=recent(bytes);
        if(fresh.empty())return local;
        if(!cancelled)save(cache,bytes);
        return {std::move(fresh),"METAR"};
    }
};
WeatherFeed::WeatherFeed(fs::path cache,fs::path file,bool online):impl(std::make_unique<Impl>()) {
    impl->cache=cache/"weather-v1"/"metars.csv.gz";
    impl->file=std::move(file);
    impl->online=online;
    update(false);
}
WeatherFeed::~WeatherFeed(){
    impl->cancelled=true;
    if(impl->worker.valid()) impl->worker.wait();
}
bool WeatherFeed::pending()const{return impl->worker.valid();}
const ObservationSet& WeatherFeed::reports()const{return impl->current.reports;}
std::string_view WeatherFeed::source()const{return impl->current.name;}
void WeatherFeed::update(bool capture) {
    using namespace std::chrono;
    if(!pending() && steady_clock::now()>=impl->refresh) {
        impl->worker=std::async(std::launch::async,[p=impl.get()]{return p->fetch();});
        impl->refresh=steady_clock::time_point::max();
    }
    if(!pending() || (!capture && impl->worker.wait_for(seconds(0))!=std::future_status::ready))return;
    try {
        impl->selected=nullptr;
        impl->checked=false;
        impl->current=impl->worker.get();
    } catch(const std::exception& e){
        std::fprintf(stderr,"Weather snapshot failed (%s)\n",e.what());
        impl->current={};
    }
    if(impl->current.reports.empty()){
        if (!impl->file.empty())throw std::runtime_error("No valid METAR rows in weather file");
        if (capture)throw std::runtime_error("No recent airport observations available for capture");
        std::fprintf(stderr,"No recent weather observations available, retaining scripted or fair weather\n");
    } else {
        std::printf("Weather snapshot: %zu stations | %s\n",impl->current.reports.size(),impl->current.name.data());
    }
    // A capture uses a single snapshot for its entire duration.
    if(impl->online && impl->file.empty() && !capture)
        impl->refresh=steady_clock::now()+minutes(10);
}
std::string_view WeatherFeed::label()const{return impl->label;}
const Observation* WeatherFeed::current()const{return impl->selected;}
void WeatherFeed::track(Flight& flight,bool capture) {
    update(capture);
    if(impl->checked && flight.sky.observation && length(impl->last-flight.cam.eye)<750.)return;
    if(reports().empty()){
        impl->label=pending()?"METAR LOADING":"METAR UNAVAILABLE";
        return;
    }
    impl->last=flight.cam.eye;
    bool initial=!impl->checked;
    impl->checked=true;
    auto report=nearestObservation(reports(),geographic(flight.cam.eye),
                       impl->selected ? impl->selected->station : std::string_view{});
    if(!initial && report==impl->selected && flight.sky.observation)return;
    bool immediate=!flight.sky.observation && capture;
    impl->selected=report;
    if(!report) {
        impl->label="NO LOCAL METAR";
        flight.setWeather(Weather::Fair,immediate,weatherState(Weather::Fair));
        return;
    }
    flight.setWeather(report->description,immediate,report->state);
    auto day=std::chrono::floor<std::chrono::days>(report->time);
    auto stamp=std::chrono::duration_cast<std::chrono::minutes>(report->time-day).count();
    char label[96];
    std::snprintf(label,sizeof(label),"%s %s %02d%02dZ",source().data(),report->station.c_str(),
                  int(stamp/60),int(stamp%60));
    impl->label=label;
    std::printf("Weather: %s | %s | %.0f m MSL | %.1f m/s wind\n",label,weatherName(report->description).data(),
                     report->state.layer.y,std::hypot(report->state.wind.x,report->state.wind.y));
}
} // namespace frog
