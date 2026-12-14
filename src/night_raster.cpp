#include "night_map.hpp"
#include "vector_wire.hpp"

namespace frog {
namespace {
using namespace vector_tile;

// The red channel holds a filtered line integral of lamps and traffic.
// Green separates dark water, vegetation, unknown land (64), residential
// districts and bright commercial/industrial areas, in increasing order.
struct LandUse {
    uint8_t light{};
    uint8_t priority{};
};
LandUse landUse(const Attributes& a) {
    auto k = a.kind;
    if (a.layer == Layer::water)
        return {0, 8};
    if (a.layer == Layer::cover) {
        if (k == "wood" || k == "grass" || k == "wetland" || k == "farmland" || k == "sand")
            return {12,5};
    }
    if (a.layer == Layer::aeroway) {
        if (k == "terminal") return {218,7};
        if (k == "apron") return {107,7};
        return {14,6};
    }
    if (a.layer == Layer::landuse) {
        if (k == "residential") return {132,1};
        if (k == "railway") return {89,2};
        if (k == "school" || k == "hospital" || k == "university") return {142,3};
        if (k == "industrial" || k == "port") return {197,3};
        if (k == "retail" || k == "commercial" || k == "stadium") return {221,4};
        if (k == "cemetery" || k == "pitch" || k == "recreation_ground") return {18,5};
    }
    return {};
}
int strand(const Attributes& a) {
    auto k=a.kind;
    if (a.layer != Layer::transportation || a.paving == Paving::loose)
        return 0;
    if (k=="motorway") return 251;
    if (k=="trunk") return 227;
    if (k=="primary") return 195;
    if (k=="secondary") return 161;
    if (k=="tertiary") return 126;
    if (k=="minor") return 76;
    if (k=="service" || k=="busway") return 51;
    return 0;
}

struct Raster : CoverageRaster {
    std::vector<uint8_t> field, priority;
    double scale;
    bool local;
    std::vector<Float4> taxi;
    explicit Raster(TileKey key) : field(lightBytes), priority(side*side), local(key.z == streetZoom) {
        auto step = 360.*rad / (1 << key.z);
        double lat = std::atan(std::sinh(180.*rad-(key.y+.5)*step));
        scale = double(side)/(radius*step*std::cos(lat));
        for (size_t i=1; i<field.size();i+=2)
            field[i]=64;
    }
    void polygon(const Attributes& a, const Polygon& polygon) {
        auto ink = landUse(a);
        if (!ink.priority)
            return;
        scan(polygon,[&](int j,int left,int right,float begin,float end){
            for(int x=left;x<right;++x){
                auto index=(j/2)*side+x;
                auto& old=priority[index];
                if (ink.priority<old || float(x)+.5f<begin || float(x)+.5f>end)
                    continue;
                auto& target=field[index*2+1];
                target=old==ink.priority ? std::max(ink.light,target) : ink.light;
                old=ink.priority;
            }
        });
    }

    // Follow the mapped centre line, carrying fractional spacing through
    // bends. The position includes the map tile's clipping buffer. Only
    // one tile owns each lamp. Heights 254 and 255 identify the inset
    // centre and low edge lamps in fixture.vert.
    void taxiway(std::span<const Vertex> path) {
        constexpr size_t limit = 3072;
        auto put=[&](double x,double y,int kind) {
            float u=float(x/side),v=float(y/side);
            if(u>=0 && v>=0 && u<1 && v<1 && taxi.size()<limit)
                taxi.push_back({u,v,float(kind<<16),0});
        };
        double spacing=scale*30., next=spacing*.47;
        bool edges=true;
        for(size_t j=1;j<path.size() && taxi.size()<limit;++j) {
            auto a=path[j-1], b=path[j];
            double dx=b.x-a.x,dy=b.y-a.y;
            double length=std::sqrt(dx*dx+dy*dy);
            if(length<1.e-6)continue;
            dx/=length;
            dy/=length;
            charge(1+int(length/spacing));
            for(;next<length && taxi.size()<limit;next+=spacing) {
                double x=a.x+next*dx, y=a.y+next*dy;
                put(x,y,254);
                if(edges)for(int sign:{-1,1}) {
                    double offset=scale*8.7*sign;
                    put(x-dy*offset,y+dx*offset,255);
                }
                edges=!edges;
            }
            next-=length;
        }
    }

    // Sample a compact kernel on the closest points of each segment.
    // Iterate along its longer axis so a diagonal does O(length) work.
    // Adjacent clipped segments combine with max to avoid bright joints.
    void line(const Attributes& a, std::span<const Vertex> path) {
        if (local && a.layer==Layer::aeroway && a.kind=="taxiway")
            taxiway(path);
        int level=strand(a);
        if (!level) return;
        double width = .79 + std::min(1.3,scale*(level > 200 ? 5.2 : 2.3));
        double gain = level * std::clamp(3.3*std::sqrt(scale),.50,1.05);
        for (size_t j=1;j<path.size();j++) {
            auto p=path[j-1],q=path[j];
            bool swap=std::abs(p.y-q.y)>std::abs(p.x-q.x);
            if(swap) {
                std::swap(p.x,p.y);
                std::swap(q.x,q.y);
            }
            if(q.x<p.x) std::swap(p,q);
            double dx=q.x-p.x,dy=q.y-p.y;
            if(dx<1.e-6) continue;
            double inv=1./(dx*dx+dy*dy);
            int first=std::max(0,int(std::floor(p.x-width)));
            int last=std::min(side-1,int(std::floor(q.x+width)));
            if (first>last) continue;
            charge((last-first+1)*int(3.+3.*width));
            for(int i=first;i<=last;i++){
                double u=i+.5-p.x;
                double y=p.y+dy*std::clamp(u/dx,0.,1.);
                int top=std::max(0,int(std::floor(y-1.42*width)));
                int bottom=std::min(side-1,int(std::floor(y+1.42*width)));
                for(int n=top;n<=bottom;n++){
                    double v=n+.5-p.y;
                    double t=std::clamp((u*dx+v*dy)*inv,0.,1.);
                    double xerr=u-t*dx,yerr=v-t*dy;
                    double x=(xerr*xerr+yerr*yerr)/(width*width);
                    if(x>=1.)continue;
                    int index=swap?i*side+n:n*side+i;
                    double energy=gain*(1.-x)*(1.-x);
                    auto& out=field[2*index];
                    out=std::max(out,uint8_t(std::min(255.,energy+.5)));
                }
            }
        }
    }
};
} // namespace

std::vector<uint8_t> decodeNightMap(TileKey key, std::span<const uint8_t> pbf, LightSources* lights) {
    if(!lightLevel(key.z) || key.x<0 || key.y<0 || key.x>=(1<<key.z) || key.y>=(1<<key.z))
        vector_tile::wire::invalid();
    Raster raster(key);
    vector_tile::wire::decode(raster,pbf);
    if (lights) {
        auto city=resolveNightLights(key,raster.field);
        if(raster.taxi.empty()) {
            *lights=std::move(city);
        } else {
            // Thin the city evenly only when the two sets exceed one
            // page. Preserve block order for the coarse frustum cull.
            LightSources mixed;
            size_t size=city.points.size();
            size_t keep=std::min(size,lightsPerTile-raster.taxi.size());
            mixed.points.reserve(keep+raster.taxi.size());
            float page=float(1088+(key.y&7)*8+(key.x&7));
            for(int b=0;b<16;b++) {
                for(size_t i=city.offsets[b];i<city.offsets[b+1];++i)
                    if (keep==size || i*keep/size!=(i+1)*keep/size)
                        mixed.points.push_back(city.points[i]);
                for(auto p:raster.taxi) {
                    if (int(p.x*4)+4*int(p.y*4)!=b)continue;
                    p.w=page;
                    mixed.points.push_back(p);
                }
                mixed.offsets[b+1]=uint16_t(mixed.points.size());
            }
            *lights=std::move(mixed);
        }
    }
    return std::move(raster.field);
}
// Importance sample the bright tail of each completed raster on the
// decoder thread. One emitter at most per 8x8 cell. A weighted lottery
// favors the strongest roads without putting lamps on a regular lattice.
// Resolve after all layers so parks and water suppress off-road lights.
LightSources resolveNightLights(TileKey key, std::span<const uint8_t> map) {
    LightSources result;
    if (!lightLevel(key.z) || map.size()!=lightBytes)
        return result;
    constexpr int side = vectorGroundSide, cell = 8, block=side/4;
    static_assert((side/cell)*(side/cell) == lightsPerTile);
    bool coarse = key.z == mainRoadZoom;
    float page=float(1024 + (coarse?0:64)+(key.y&7)*8+(key.x&7));
    uint32_t id = (uint32_t(key.y)*4096u+uint32_t(key.x)) ^ (uint32_t(key.z) << 27);
    auto scramble=[](uint32_t v) {
        v ^= v >> 16;
        v *= 0x7feb352du;
        v ^= v >> 15;
        v *= 0x846ca68bu;
        return v ^ (v >> 16);
    };
    uint32_t seed = scramble(id);
    result.points.reserve(128);
    for (int b=0;b<16;b++){
        int y0=(b/4)*block, x0=(b%4)*block;
        for (int y=y0;y<y0+block;y+=cell) for (int x=x0;x<x0+block;x+=cell) {
            int hit=0;
            uint32_t total=0;
            for (int j=y;j<y+cell;++j) for (int i=x;i<x+cell;++i) {
                int index=j*side+i;
                uint32_t road=map[2*index], district=map[2*index+1];
                uint32_t power=road*road;
                if (district>=190) power+=coarse?630u:1030u;
                if (!power || (district==0 && road<80)) continue;
                total+=power;
                if (uint64_t(scramble(seed ^ uint32_t(index)))*total < (uint64_t(power)<<32))
                    hit=index;
            }
            uint32_t h=scramble(seed+uint32_t(y*side+x)+0x5b591e99u);
            if (total < ((h&65535u)*(coarse?2u:3u))) continue;
            if (!total) continue;
            int road=map[hit*2], district=map[hit*2+1];
            auto random=[&](){h=scramble(h+1);return int(h>>24);};
            float u=(float(hit%side)+(.09f+.0032f*random()))/side;
            float v=(float(hit/side)+(.09f+.0032f*random()))/side;
            bool yard=district>=190;
            int elevation=road>168?10+random()%8:6+random()%6;
            if (yard && road<110) elevation+=5+random()%31;
            int white=std::clamp(random()+(yard?56:road>=146?-63:-10), 0,255);
            int strength=std::min(255,18+random()/3+road/3+(yard?49:0));
            int peak=random();
            if (peak>=235) strength=std::min(255,strength+(peak-233)*7);
            uint32_t traits=uint32_t(strength | (white<<8) | (elevation<<16));
            result.points.push_back({u,v,float(traits),page});
        }
        result.offsets[b+1]=uint16_t(result.points.size());
    }
    return result;
}
} // namespace frog
