#include "night_map.hpp"
#include <algorithm>
#include <cstring>

namespace frog {
namespace {
constexpr unsigned mainSlots=24;
int tableIndex(TileKey key) {
    if (key.z==radianceKey)
        return 128+(key.y&3)*4+(key.x&3);
    return (key.z==mainRoadZoom?0:64) + (key.y&7)*8+(key.x&7);
}
} // namespace

std::vector<TileKey> selectNightTiles(const Camera& cam, bool radiance) {
    auto at=geographic(cam.eye);
    if(at.alt>86500. || std::abs(at.lat)>=85.05 || cam.pitch>cam.fov*.71)
        return {};
    double east=std::sin(cam.yaw)*std::cos(cam.pitch);
    double south=-std::cos(cam.yaw)*std::cos(cam.pitch);
    std::vector<TileKey> keys;
    if (radiance && at.lat > -66. && at.lat < 76.) {
        int cx=int((180.+at.lon)*.5+.5), cy=int((90.-at.lat)*.5+.5);
        for(int y=cy-2;y<cy+2;y++)
            for(int x=cx-2;x<cx+2;x++)
                keys.push_back({radianceKey,(x+radianceWidth)%radianceWidth,y});
        auto score=[&](TileKey key) {
            return std::hypot(std::remainder(key.x+.5-(180.+at.lon)*.5,double(radianceWidth)),
                              key.y+.5-(90.-at.lat)*.5);
        };
        std::stable_sort(keys.begin(),keys.end(),[&](auto a,auto b){return score(a)<score(b);});
    }
    for(int z:{mainRoadZoom,streetZoom}){
        if(z==streetZoom && at.alt>31000.)continue;
        int n=1<<z;
        auto q=mercator(at,z);
        struct Candidate { TileKey key; double score; };
        std::array<Candidate,64> nearby{};
        unsigned count=0;
        // A centred eight-by-eight working window is collision free in
        // the GPU table even at the east/west date line.
        int x0=int(q.x+.5)-4,y0=int(q.y+.5)-4;
        for(int y=std::max(0,y0);y<std::min(n,y0+8);++y){
            for(int x=x0;x<x0+8;++x){
                double dx=x+.5-q.x,dy=y+.5-q.y;
                double distance=std::hypot(dx,dy);
                double ahead=dx*east+dy*south;
                double score=distance-.57*ahead*smooth(.62,1.85,distance);
                nearby[count++]={{z,x&(n-1),y},score};
            }
        }
        std::sort(nearby.begin(),nearby.begin()+count,[](auto a,auto b){
            if(a.score!=b.score)return a.score<b.score;
            return a.key.y==b.key.y?a.key.x<b.key.x:a.key.y<b.key.y;
        });
        unsigned wanted=z==mainRoadZoom?20:34;
        for(unsigned i=0;i<std::min(count,wanted);i++)
            keys.push_back(nearby[i].key);
    }
    return keys;
}
int NightMap::find(TileKey key) const {
    for(unsigned i=0;i<slots.size();i++)
        if(slots[i].key==key)return int(i);
    return -1;
}
void NightMap::request(uint64_t frame, std::vector<TileKey>& missing) {
    for(auto key:wanted) {
        int i=find(key);
        if(i>=0)slots[i].touched=frame;
    }
    for(auto key:wanted){
        int i=find(key);
        if(i<0){
            unsigned first=key.z==radianceKey ? lightSlots : key.z==streetZoom ? mainSlots : 0u;
            unsigned last=key.z==radianceKey ? nightSlots : key.z==streetZoom ? lightSlots : mainSlots;
            auto e=std::min_element(slots.begin()+first,slots.begin()+last,
                                    [](auto& a,auto& b){return a.touched<b.touched;});
            *e={key,frame,0.f,false};
            i=int(e-slots.begin());
        }
        if(!slots[i].ready)missing.push_back(key);
    }
}
int NightMap::receive(TileKey key, LightSources lights) {
    int slot=find(key);
    if(slot<0 || slots[slot].ready)return -1;
    slots[slot].lights=std::move(lights);
    slots[slot].ready=true;
    return slot;
}
void NightMap::advance(double seconds,bool instant) {
    for(auto& slot:slots)
        if(slot.ready)slot.alpha=instant?1.f:std::min(1.f,slot.alpha+float(std::max(seconds,0.)*1.7));
}
unsigned NightMap::matched(bool radiance) const {
    unsigned count=0;
    for(auto key:wanted){
        if ((key.z==radianceKey)!=radiance) continue;
        int i=find(key);
        if(i>=0 && slots[i].ready)++count;
    }
    return count;
}
LightTable NightMap::table() const {
    LightTable table{};
    if(wanted.empty())return table;
    for(unsigned i=0;i<slots.size();i++){
        const auto& slot=slots[i];
        if(!slot.ready)continue;
        auto k=slot.key;
        auto& page=table[tableIndex(k)];
        if(page.layer && slots[(page.layer&255u)-1u].touched>slot.touched)continue;
        uint32_t fade=uint32_t(std::round(255.*smooth(0.,1.,slot.alpha)));
        page={uint32_t(k.x),uint32_t(k.y),i+1u+(fade<<8),0};
    }
    updatePageEdges(std::span<Page,64>(table.data(),64),mainRoadZoom);
    updatePageEdges(std::span<Page,64>(table.data()+64,64),streetZoom);
    return table;
}
// Reject whole groups behind the eye before feeding the lamp pipeline.
// A reflected ray has the same horizontal extent, with a slightly wider
// guard band. Leave vertical rejection and terrain occlusion to the GPU.
uint32_t NightMap::gather(const Frame& frame, const LightTable& pages, std::span<Float4> vertices) const {
    if (wanted.empty() || frame.eye.y > 46000.f || frame.sun.y >= .025f || frame.world.w != 0.f)
        return 0;
    uint32_t count = 0;
    double tangent = frame.rightTan.w + .145;
    double plane = std::sqrt(tangent * tangent + 1.);
    for (size_t i = 0; i < 128; ++i) {
        const auto& page = pages[i];
        if ((page.layer >> 8u) == 0)
            continue;
        const auto& lamps = slots[(page.layer & 255u) - 1u].lights;
        if (lamps.points.empty())
            continue;
        double width = i < 64 ? 8. : 2.;
        double step = 360.*rad / 8192.;
        double u = std::remainder(page.x*width - frame.mercator.x - frame.mercator.z,8192.);
        double v = page.y*width - frame.mercator.y - frame.mercator.w;
        for (int y=0; y<4; y++) {
            double north = 180.*rad - (page.y + (y+.5)/4.) * width * step;
            double scale = step * radius / std::cosh(north);
            double span = width * scale / 4.;
            double z = (v+(y+.5)*width/4.) * (.5*scale + .5*step*radius*frame.globe.x);
            for (int x=0; x<4; x++) {
                int b = y*4+x;
                uint32_t first = lamps.offsets[b], n = lamps.offsets[b+1] - first;
                if (!n || first+n > lamps.points.size() || count+n > vertices.size())
                    continue;
                double east = (u+(x+.5)*width/4.) * scale;
                double square = east*east + z*z;
                double height = -frame.eye.y - square / (2.*radius);
                double range = i<64 ? 66000. : 35000.;
                double bound = span*.75 + .025*std::sqrt(square);
                if (square > (range+bound)*(range+bound))
                    continue;
                double lateral = east * frame.rightTan.x + z * frame.rightTan.z;
                double ahead = east * frame.forwardTime.x + height * frame.forwardTime.y + z * frame.forwardTime.z;
                double terrain = std::abs(frame.forwardTime.y)*(5200. + std::abs(height)*.02);
                if (std::abs(lateral) > (ahead+terrain)*tangent + plane*bound)
                    continue;
                std::memcpy(vertices.data()+count, lamps.points.data()+first, sizeof(Float4)*n);
                count += n;
            }
        }
    }
    return count;
}
} // namespace frog
