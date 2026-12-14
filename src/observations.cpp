#include "observations.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <type_traits>

namespace frog {
namespace {
using namespace std::chrono;
using Text=std::string_view;
using Row=std::array<Text,96>;

// METAR raw_text is quoted and can contain commas and doubled quotes.
// Fields consumed below are ASCII codes and numbers, so no unescaping
// of that free text or memory allocation per column is necessary.
size_t fields(Text line, Row& values) {
    if (line.ends_with('\r')) line.remove_suffix(1);
    size_t n=0;
    for(;;){
        if(n==values.size())return 0;
        if (line.starts_with('"')) {
            line.remove_prefix(1);
            size_t end=0;
            for(;;){
                end=line.find('"',end);
                if(end==Text::npos)return 0;
                if(end+1==line.size() || line[end+1]==',')break;
                if(line[end+1]!='"')return 0;
                end+=2;
            }
            values[n++]=line.substr(0,end);
            line.remove_prefix(end+1);
        } else {
            auto end=line.find(',');
            if(end==Text::npos)end=line.size();
            values[n++]=line.substr(0,end);
            line.remove_prefix(end);
        }
        if (line.empty())return n;
        line.remove_prefix(1);
    }
}

template<typename T> std::optional<T> number(Text t, T minimum,T maximum){
    // The feed contains ordinary, dot-separated decimals. Parsing those
    // directly avoids locales and floating from_chars on older libc++.
    if(t.empty() || t.size()>16)return {};
    bool minus=t.front()=='-';
    if(minus || t.front()=='+') t.remove_prefix(1);
    if(t.empty())return {};
    double sum=0.,scale=1.;
    bool fraction=false, digits=false;
    for(char c:t) {
        if(c=='.' && !fraction && std::is_floating_point_v<T>) {
            fraction=true;
        } else {
            if(c<'0'||c>'9')return {};
            sum=10.*sum+(c-'0');
            if(fraction)scale*=10.;
            digits=true;
        }
    }
    double value=(minus?-sum:sum)/scale;
    if(!digits || value<minimum || value>maximum)return {};
    return T(value);
}

std::optional<sys_seconds> timestamp(Text t) {
    if (t.size()<20 || t[4]!='-' || t[7]!='-' || t[10]!='T' || t[13]!=':' || t[16]!=':' || !t.ends_with('Z'))return {};
    auto y=number(t.substr(0,4),1900,2199), m=number(t.substr(5,2),1,12),d=number(t.substr(8,2),1,31);
    auto h=number(t.substr(11,2),0,23),n=number(t.substr(14,2),0,59),s=number(t.substr(17,2),0,60);
    if(!y||!m||!d||!h||!n||!s)return {};
    if(t.size()>20) {
        if(t[19]!='.' || t.size()<22 || t.size()>30)return {};
        for (auto c:t.substr(20,t.size()-21)) if(c<'0'||c>'9')return {};
    }
    auto date=year{*y}/month{unsigned(*m)}/day{unsigned(*d)};
    if(!date.ok())return {};
    return sys_days(date)+hours(*h)+minutes(*n)+seconds(*s);
}

struct Columns {
    size_t station,time,lat,lon,elev,temp,dir,speed,gust,vis,wx,vertical;
    std::array<size_t,4> clouds{};
    size_t count{};
    bool populate(std::span<const Text> names) {
        auto index=[&](Text name){
            auto i=std::find(names.begin(),names.end(),name);
            return i==names.end()?Row{}.size()-1:size_t(i-names.begin());
        };
        station=index("station_id");time=index("observation_time");
        lat=index("latitude");lon=index("longitude");elev=index("elevation_m");
        temp=index("temp_c");dir=index("wind_dir_degrees");speed=index("wind_speed_kt");
        gust=index("wind_gust_kt");vis=index("visibility_statute_mi");wx=index("wx_string");
        vertical=index("vert_vis_ft");
        for(size_t i=0;i+1<names.size() && count<clouds.size();++i)
            if(names[i]=="sky_cover" && names[i+1]=="cloud_base_ft_agl")clouds[count++]=i;
        return std::max({station,time,lat,lon,wx})<names.size() && count>0;
    }
};

float cover(Text code){
    if(code=="FEW")return .17f;
    if(code=="SCT")return .40f;
    if(code=="BKN")return .69f;
    if(code=="OVC")return .95f;
    if(code=="VV")return .99f;
    return 0.f;
}

std::optional<Observation> decode(const Row& row,const Columns& col) {
    auto id=row[col.station];
    auto when=timestamp(row[col.time]);
    auto lat=number(row[col.lat],-90.,90.),lon=number(row[col.lon],-180.,180.);
    if(!lat || !lon || !when || id.size()<3 || id.size()>6 || id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=Text::npos)return {};
    auto elevation=number(row[col.elev],-450.,6100.).value_or(0.);
    Geo location{*lat,*lon,elevation};
    Text wx=row[col.wx];
    auto has=[&](Text token){ return wx.find(token)!=Text::npos; };
    const bool storm=has("TS")||has("FC");
    const bool snow=has("SN") || has("SG") || has("PL");
    const bool rain=has("RA") || has("DZ") || has("GR") || has("GS") || has("UP");
    const bool fog=has("FG")||has("BR")||has("FZFG");
    const bool precip=rain||snow;
    float amount=0;
    std::optional<float> base;
    std::optional<float> firstBase;
    float firstCover = 0.f;
    for(size_t i=0;i<col.count;i++){
        size_t field=col.clouds[i];
        float coverHere=cover(row[field]);
        amount=std::max(amount,coverHere);
        auto height=number(row[field+1],0.f,55000.f);
        // First substantial deck, falling back to a scattered or thin layer.
        if(coverHere && height && (!base || coverHere>=.65f)){
            if (!firstBase) {
                firstBase = *height;
                firstCover = coverHere;
            }
            base=*height;
            if (coverHere>=.65f) break;
        }
    }
    if(auto vv=number(row[col.vertical],0.f,20000.f);vv&&!base)base=*vv;
    Weather type=storm?Weather::Storm:snow?Weather::Snow:rain?Weather::Rain:fog?Weather::Fog:
                 amount>=.87f?Weather::Overcast:amount>=.5f?Weather::Broken:amount>0?Weather::Fair:Weather::Clear;
    auto value=weatherState(type);
    auto& layer=value.layer;
    layer.x=std::max(amount,storm?.92f:precip?.79f:fog?.44f:0.f);
    if(base)layer.y=std::max(32.f,float(elevation)+*base*.3048f);
    else layer.y+=float(std::max(0.,elevation));
    // Preserve an observed FEW/SCT below the first substantial deck.
    // Thickness is inferred, since these reports supply only the base.
    value.scud = {};
    if (firstBase && base && *firstBase < *base) {
        float bottom = std::max(32.f,float(elevation)+*firstBase*.3048f);
        float depth = std::min(820.f,.71f*(layer.y-bottom));
        if (depth > 35.f)
            value.scud = {firstCover,bottom,depth,.87f};
    }
    if(!precip && !storm && base && *base>14000)layer.z=850;
    auto visible=row[col.vis];
    bool unlimited=visible.ends_with('+');
    if(unlimited)visible.remove_suffix(1);
    if(auto miles=number(visible,0.f,100.f);miles&&!unlimited) {
        // Contrast extinction as a visual hint. The shader also integrates
        // clean air, so take out its contribution at long visibility.
        float km=std::max(.16f,*miles*1.609344f);
        float haze=std::clamp(2.2f/km-.073f,.0f,2.8f);
        if(fog)layer.w=std::max(.25f,haze);
        else layer.w=std::max(layer.w*.58f,haze);
        if(layer.w>.025f && !layer.x)layer.x=.01f;
    }
    // METAR winds give the direction of origin. Our local tangent frame
    // has +X to the east and +Z to the south.
    constexpr float knot=.51444445f;
    auto heading=number(row[col.dir],0.f,360.f);
    auto speed=number(row[col.speed],0.f,220.f);
    auto gust=number(row[col.gust],0.f,250.f).value_or(0)*knot;
    if(speed){
        auto wind=Wind::from(heading.value_or(0.f),*speed*knot);
        value.wind.x=wind.east;
        value.wind.y=wind.south;
    }
    float strength=has("+")?1.f:has("-")?.32f:.66f;
    if (has("DZ")) strength*=.54f;
    value.wind.z=rain?strength:0.f;
    value.snowfall=snow?strength:0.f;
    return Observation{std::string(id),*when,location,position(*lat,*lon,0.),type,value,
                       number(row[col.temp],-98.f,65.f),gust};
}
} // namespace

ObservationSet readObservations(std::span<const uint8_t> bytes) {
    if(bytes.empty()||bytes.size()>(16u<<20))return {};
    std::vector<uint8_t> unpacked;
    if(bytes.front()==31){
        if(!weather_io::decompress(bytes,unpacked))return {};
        bytes=unpacked;
    }
    Text csv{reinterpret_cast<const char*>(bytes.data()),bytes.size()};
    ObservationSet result;
    Columns col{};
    size_t width=0;
    while(!csv.empty() && result.size()<32000){
        size_t end=csv.find('\n');
        auto text=csv.substr(0,end);
        csv.remove_prefix(end==Text::npos?csv.size():end+1);
        if(text.size()<10 || text.size()>4096) continue;
        Row row{};
        size_t count=fields(text,row);
        if(count==0 || count>=row.size())continue;
        if(!width) {
            if(col.populate(std::span<const Text>(row.data(),count)))width=count;
            else col={};
        } else if(count==width) {
            if(auto report=decode(row,col))result.push_back(std::move(*report));
        }
    }
    std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){
        if(a.station!=b.station)return a.station<b.station;
        return a.time>b.time;
    });
    auto same=[](const auto& a,const auto& b){return a.station==b.station;};
    result.erase(std::unique(result.begin(),result.end(),same),result.end());
    return result;
}

const Observation* nearestObservation(std::span<const Observation> reports,Geo at,std::string_view previous) {
    Vec3 ground=position(at.lat,at.lon,0.);
    const Observation* selected=nullptr;
    constexpr double range=165000.;
    double best=range*range;
    for(auto& report:reports) {
        auto delta=report.position-ground;
        auto distance2=dot(delta,delta);
        if(distance2>=range*range)continue;
        // Give the last station a small margin against oscillation when
        // crossing the perpendicular bisector between two airfields.
        if(report.station==previous)distance2*=.86;
        if(distance2<best){best=distance2;selected=&report;}
    }
    return selected;
}
} // namespace frog
