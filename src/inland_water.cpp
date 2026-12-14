#include "inland_water.hpp"
#include "lake_banks.hpp"
#include <algorithm>
#include <numeric>

namespace frog {
namespace {
constexpr int n=vectorGroundSide;
constexpr int probesPerLake=11;
constexpr size_t total=citySlots*lakeSlots;
template<class Visit> void adjacent(int i, Visit visit){
    if(i%n>0) visit(i-1);
    if(i%n<n-1) visit(i+1);
    if(i>=n) visit(i-n);
    if(i<n*(n-1)) visit(i+n);
}
struct BasinPatch {
    size_t offset{}, area{};
};
bool larger(BasinPatch a,BasinPatch b){
    return a.area==b.area ? a.offset<b.offset : a.area>b.area;
}
// Only join actual water along an edge. Two different lakes may have
// overlapping margins, or even a single narrow levee between them.
struct Components {
    std::array<unsigned,total> parent;
    Components() { std::iota(parent.begin(),parent.end(),0u); }
    unsigned root(unsigned i) {
        while (parent[i]!=i) {
            parent[i]=parent[parent[i]];
            i=parent[i];
        }
        return i;
    }
    void match(unsigned a,const VectorTile& left,unsigned b,const VectorTile& right,bool horizontal) {
        for(int p=0;p<n;p++){
            auto l=left.basins[horizontal?p*n+n-1:(n-1)*n+p];
            auto r=right.basins[horizontal?p*n:p];
            if((l&7)==7 && (r&7)==7){
                unsigned one=root(a*lakeSlots+(l>>3)),two=root(b*lakeSlots+(r>>3));
                parent[two]=one;
            }
        }
    }
};
} // namespace

void prepareLakes(VectorTile& tile) {
    auto& mask=tile.basins;
    if(mask.empty()) return;
    bool streams=false;
    for(int i=0;i<n*n;i++) {
        if(mask[i]==streamBed) {
            if(tile.channels[i]>0) mask[i]=0;
            else streams=true;
        } else if(tile.channels[i]>100 || tile.ground[4*i+1]<24)
            mask[i]=0;
    }

    // Use a single worklist, even on pages with many small pools. Keep
    // only the largest 31 connected components. Unsupported water stays
    // painted at its original elevation.
    std::array<BasinPatch,lakeSlots> best{};
    std::vector<int> cells;
    for(int i=0;i<n*n;i++){
        if(mask[i]!=1)continue;
        size_t start=cells.size();
        auto visit=[&](int j){
            if(mask[j]==1){ mask[j]=0; cells.push_back(j); }
        };
        visit(i);
        for(size_t j=start;j<cells.size();j++) adjacent(cells[j],visit);
        BasinPatch p{start,cells.size()-start};
        if(p.area>=8 && larger(p,best[lakeSlots-2])){
            best.back()=p;
            for(size_t j=lakeSlots-1;j && larger(best[j],best[j-1]);--j)
                std::swap(best[j],best[j-1]);
        }
    }
    if(!best.front().area){if(!streams)mask.clear();return;}
    std::vector<int> rim;
    for(unsigned k=0;k<lakeSlots-1 && best[k].area;k++){
        auto [start,area]=best[k];
        auto body=std::span<int>(cells).subspan(start,area);
        for(int i:body)mask[i]=uint8_t(((k+1)<<3)|7);
        auto interior=[&](int i){
            int x=i%n, y=i/n;
            return x>=2 && y>=2 && x<n-2 && y<n-2 &&
                mask[i-2]==mask[i] && mask[i+2]==mask[i] &&
                mask[i-2*n]==mask[i] && mask[i+2*n]==mask[i];
        };
        for(int i:body)
            if(!interior(i))rim.push_back(i);
        auto mid=std::partition(body.begin(),body.end(),interior);
        // Sort in geographic order for deterministic probes, independent
        // of library partition order and polygon winding.
        if(mid-body.begin()>=probesPerLake)body=body.first(size_t(mid-body.begin()));
        std::sort(body.begin(),body.end());
        Lake& lake=tile.lakes.emplace_back();
        lake.area=uint32_t(area);
        lake.count=std::min(uint32_t(body.size()),uint32_t(lake.probes.size()));
        for(unsigned j=0;j<lake.count;j++){
            int i=body[body.size()*(2*j+1)/(2*lake.count)];
            double scale=tile.span/n;
            lake.probes[j]=tileLocation(tile,{float((i%n+.5-n*.5)*scale),float((i/n+.5-n*.5)*scale)});
        }
    }
    // A narrow, nearly level lip just outside the painted edge keeps
    // subpixel shallows from climbing the bank. Decay over ~12 metres.
    size_t start=0;
    for(int weight:{6,5,3,1}){
        size_t end=rim.size();
        for(size_t k=start;k<end;k++){
            int i=rim[k];
            adjacent(i,[&](int j){
                if(!mask[j] && tile.channels[j]<24){
                    mask[j]=uint8_t((mask[i]&0xf8)|weight);
                    rim.push_back(j);
                }
            });
        }
        start=end;
    }
    prepareLakeBanks(tile);
}

// Aerial mosaics contain variable sun angle and occasional outliers
// from bridges, shadow and bright boats. The median of the interior
// probes gives the shader a tint cue without baking those into the water.
static uint32_t lakeColor(const Lake& lake,const HeightLayer& pages) {
    std::array<std::array<uint8_t,probesPerLake>,3> samples{};
    int count=0;
    for(unsigned k=0;k<lake.count;++k){
        auto rgb=pages.waterSample(lake.probes[k]);
        if(!rgb || (*rgb)[1]<10 || (*rgb)[1]>146 || (*rgb)[0]>153 || (*rgb)[2]>172)
            continue;
        for(int c=0;c<3;c++)samples[c][count]=(*rgb)[c];
        ++count;
    }
    if(count<3)return 0;
    uint32_t out=0;
    for(int c=0;c<3;c++){
        auto& channel=samples[c];
        std::sort(channel.begin(),channel.begin()+count);
        out|=uint32_t(channel[count/2])<<(8*c);
    }
    return out;
}

void resolveLakes(std::span<const CityEntry> entries, const Terrain& terrain, WaterTable& levels, LakeColors* colors) {
    levels={};
    if(colors)*colors={};
    if(!terrain.pages)return;
    entries=entries.first(std::min(entries.size(),size_t(citySlots)));
    Components components;
    for(unsigned i=0;i<entries.size();++i){
        auto& a=entries[i].tile;
        if(!a || a->lakes.empty())continue;
        for(unsigned j=0;j<entries.size();++j){
            auto& b=entries[j].tile;
            if(!b || b->lakes.empty())continue;
            bool east=b->key.y==a->key.y && b->key.x==(a->key.x+1)%(1<<cityZoom);
            bool south=b->key.x==a->key.x && b->key.y==a->key.y+1;
            if(east||south)components.match(i,*a,j,*b,east);
        }
    }
    struct Estimate {
        float level=noLake;
        unsigned area{};
        int zoom{};
        uint32_t median{};
        double squareMetres{};
    };
    std::array<Estimate,total> estimates{};
    for(unsigned i=0;i<entries.size();i++){
        const auto& tile=entries[i].tile;
        if(!tile)continue;
        for(unsigned j=0;j<tile->lakes.size();j++){
            const auto& lake=tile->lakes[j];
            auto& best=estimates[components.root(i*lakeSlots+j+1)];
            double pitch=tile->span/n;
            best.squareMetres+=lake.area*pitch*pitch;
            // Prefer the largest fragment with close-range DEM coverage.
            // A distant overview cannot resolve the bank of a small pond.
            int zoom=terrain.pages->zoomAt(lake.probes[lake.count/2]);
            if(zoom<11 || (best.zoom>=13 && zoom<13) ||
               (best.area>lake.area && (best.zoom>=13 || zoom<13))) continue;
            std::array<float,probesPerLake> heights{};
            for(unsigned k=0;k<lake.count;k++){
                auto at=lake.probes[k];
                double base=globalHeight(terrain.planet,at);
                base=terrain.pages->sample(at,0.,base);
                heights[k]=float(terrain.pages->refine(at,0.,base));
            }
            // Trees, buildings and bridges introduce a long positive
            // tail. A lower quantile also rejects isolated low returns.
            std::sort(heights.begin(),heights.begin()+lake.count);
            best.level=heights[lake.count/3];
            best.area=lake.area;
            best.zoom=zoom;
            if(colors && zoom>=13)best.median=lakeColor(lake,*terrain.pages);
        }
    }
    for(unsigned i=0;i<entries.size();i++){
        const auto& tile=entries[i].tile;
        if(!tile)continue;
        for(unsigned j=1;j<=tile->lakes.size();j++){
            const auto& lake=estimates[components.root(i*lakeSlots+j)];
            float h=lake.level;
            if(colors && h!=noLake){
                auto size=std::clamp(std::sqrt(lake.squareMetres)/6.+.5,1.,255.);
                (*colors)[i][j]=lake.median | (uint32_t(size)<<24);
            }
            levels[i][j]=h;
            if(h!=noLake)levels[i][0]=1.f;
        }
    }
}

// Only one planar reflection is rendered. Estimate the basin subtending
// the largest portion of the view, favouring the shoreline at the eye.
// The other bodies keep their water level and reflect the sky.
Float4 reflectionPlane(std::span<const CityEntry> entries, const CityMap& map, const Frame& f) {
    Float4 plane{map.water.x,0,0,0};
    if(f.eye.y>=2600.f)return plane;
    double greatest=.017;
    auto eye=geographic(f.camera);
    double east=radius*rad*std::cos(eye.lat*rad);
    for(unsigned i=0;i<std::min(entries.size(),size_t(citySlots));i++){
        if(!map.lakes[i][0] || map.transform[i].w<.35f)continue;
        const auto& tile=*entries[i].tile;
        // A few interior samples may miss the whole field of view when
        // looking almost straight down close to water.
        double u=std::remainder(eye.lon-tile.origin.lon,360.)*east/tile.span+.5;
        double v=(tile.origin.lat-eye.lat)*(radius*rad)/tile.span+.5;
        if(u>=0. && u<1. && v>=0. && v<1.){
            auto code=tile.basins[int(v*n)*n+int(u*n)];
            float level=map.lakes[i][code>>3];
            if((code&7)==7 && level!=noLake && f.eye.y>=level && f.eye.y<level+80.)
                return {level,1,0,0};
        }
        for(unsigned j=0;j<tile.lakes.size();++j){
            const auto& lake=tile.lakes[j];
            float level=map.lakes[i][j+1];
            if(level==noLake || level>f.eye.y+.3f)continue;
            double area=lake.area*std::pow(tile.span/n,2.);
            double score=0.;
            for(unsigned k=0;k<lake.count;k++){
                const auto& at=lake.probes[k];
                double x=east*std::remainder(at.lon-eye.lon,360.);
                double z=(eye.lat-at.lat)*(radius*rad);
                double y=level-f.eye.y;
                double r2=x*x+y*y+z*z+16.;
                double along=x*f.forwardTime.x+y*f.forwardTime.y+z*f.forwardTime.z;
                double facing=smooth(.13,.84,along/std::sqrt(r2));
                score+=area*(facing+.16*(1.-smooth(64.,2704.,r2)))/(r2+.16*area);
            }
            score*=map.transform[i].w/lake.count;
            if(score>greatest){
                greatest=score;
                plane={level,1,0,0};
            }
        }
    }
    return plane;
}

double lakeGround(const VectorTile& tile,const LakeLevels& levels,double u,double v,double h) {
    if(!levels[0] || tile.basins.empty())return h;
    double x=std::clamp(u*n-.5,0.,n-1.),y=std::clamp(v*n-.5,0.,n-1.);
    int ix=std::min(int(x),n-2),iy=std::min(int(y),n-2);
    auto corner=[&](int i){
        auto code=tile.basins[i];
        auto level=levels[code>>3];
        if(!(code>>3) || level==noLake)return h;
        return std::lerp(h,double(level)+.08*(7-(code&7)),smooth(0.,6.,code&7));
    };
    auto row=[&](int i){return std::lerp(corner(i),corner(i+1),x-ix);};
    return std::lerp(row(iy*n+ix),row((iy+1)*n+ix),y-iy);
}
} // namespace frog
