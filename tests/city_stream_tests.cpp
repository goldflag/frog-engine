#include "city_stream.hpp"
#include "tile_fixture.hpp"
#include "picking.hpp"

namespace {
using namespace test_tiles;
constexpr uint32_t side=1u<<cityZoom;
// A square with local tile coordinates 1984 through 2112 in a 4096-wide
// building layer. Both plain and gzip-encoded vector tiles are supported.
const Bytes plain{
26,39,10,8,98,117,105,108,100,105,110,103,18,22,8,42,24,3,34,16,9,128,31,128,31,26,128,2,0,0,128,2,255,1,0,15,40,128,32,120,2};
const Bytes zipped{
31,139,8,0,0,0,0,0,0,255,147,82,231,226,72,42,205,204,73,201,204,75,23,18,227,208,146,96,86,18,224,108,144,111,144,151,106,96,98,96,104,96,250,207,200,192,175,209,160,80,193,4,0,162,62,130,118,41,0,0,0};
fs::path file(const fs::path& root,TileKey key){
    auto f=path(root,key);
    return f.replace_extension(".city");
}
Bytes payload(TileKey key,const Bytes& pbf){
    Bytes encoded{'F','V','0','1'};
    uint32_t fnv=2166136261u;
    for(auto b:pbf)fnv=(fnv^b)*16777619u;
    for(auto word:{uint32_t(key.z),uint32_t(key.x),uint32_t(key.y),uint32_t(pbf.size()),0u,fnv})
        for(int i=0;i<4;i++)encoded.push_back(uint8_t(word>>(8*i)));
    encoded.insert(encoded.end(),pbf.begin(),pbf.end());
    return encoded;
}
void selected(){
    Camera a{position(0,180,500),25*rad,-11*rad};
    auto b=a;
    b.eye=position(0,-180,500);
    auto x=selectCityTiles(a,false),y=selectCityTiles(b,false);
    require(x.size()==cityWanted && x==y,"antimeridian selection");
    for(auto key:x){
        require(key.z==14 && key.x>=0 && key.x<int(side) && key.y>=0 && key.y<int(side),"valid key");
        require(std::count(x.begin(),x.end(),key)==1,"no duplicate pages");
    }
    auto check=[](double lat,double lon,double height,bool bay){
        return selectCityTiles({position(lat,lon,height)},bay);
    };
    require(check(51,0,cityCeiling+10,false).empty(),"no requests from space");
    require(check(86,0,300,false).empty(),"mercator limit");
    require(check(bayLat,bayLon,400,true).empty(),"respect custom city");
    require(!check(bayLat,bayLon,400,false).empty(),"fallback without custom chart");
    a.eye=position(0,179.98,300);
    a.pitch=0;
    a.yaw=90*rad;
    double travel=0;
    for(auto key:selectCityTiles(a,false))
        travel+=std::remainder(key.x+.5-mercator(geographic(a.eye),14).x,double(side));
    require(travel>1,"look ahead across the dateline");
}
void lightPages() {
    Camera cam{position(0,180,500),85*rad,-5*rad};
    auto keys=selectNightTiles(cam);
    cam.eye=position(0,-180,500);
    require(keys.size()==54 && keys==selectNightTiles(cam),"night date line");
    NightMap chart;
    chart.wanted=keys;
    std::vector<TileKey> missing;
    chart.request(1,missing);
    require(missing==keys,"night priorities");
    for(auto k:keys) {
        LightSources lights;
        lights.points.push_back({.124f,.124f,0,0});
        std::fill(lights.offsets.begin()+1,lights.offsets.end(),uint16_t(1));
        int i=chart.receive(k,std::move(lights));
        require(i>=0 && i<int(lightSlots) && chart.receive(k)==-1,"duplicate night page");
    }
    chart.advance(.08,false);
    auto table=chart.table();
    for(auto k:keys){
        auto p=table[(k.z==10?0:64)+(k.y&7)*8+(k.x&7)];
        require(p.x==unsigned(k.x) && p.y==unsigned(k.y) && (p.layer>>8)>0 &&
                    (p.layer>>8)<255 && p.edges!=0,"night neighbour and fade");
    }
    chart.advance(0,true);
    table=chart.table();
    auto uniforms = frameOf(cam, 1280, 720, 0., 0., 1, 0);
    uniforms.sun.y=-.32f;
    std::array<Float4,lightSlots> lamps{};
    auto count=chart.gather(uniforms,table,lamps);
    require(count>5 && count<keys.size(),"visibility culls back-facing night blocks");
    require(!chart.gather(uniforms,table,{}),"empty lamp destination");
    uniforms.sun.y=.43f;
    require(!chart.gather(uniforms,table,lamps),"daytime culls lamp list");
    auto border=table[7];
    require(border.x==1023 && (border.layer>>8)==255 && ((border.edges>>8)&255)==255,"longitude seam");
    cam.eye=position(27,53,34000);
    chart.wanted=selectNightTiles(cam);
    missing.clear();
    chart.request(2,missing);
    require(missing.size()==20 && chart.matched()==0,"high flight uses only main roads");
    cam.eye=position(27,53,270000);
    require(selectNightTiles(cam).empty(),"night map flight ceiling");
}
void radiance(){
    Scratch cache,root;
    auto file=root.path/"night-radiance.bin";
    auto seed=root.path/"vectors";
    // A zlib member for 512 squared identical mid-grey measurements.
    Bytes compressed{120,156,237,193,49,1,0,0,0,194,160,234,139,238,109,7,160};
    compressed.resize(271,0);
    compressed.insert(compressed.end(),{222,0,147,105,30,1});
    Bytes archive{'F','V','N','1'};
    auto append=[&](uint32_t word){
        for(int i=0;i<4;i++)archive.push_back(uint8_t(word>>(8*i)));
    };
    append(180);append(90);append(512);append(16);
    append(0xa96e59e7u);
    uint32_t offset=24+180*90*12;
    for(int page=0;page<180*90;++page){
        append(offset);
        append(page?0:277);
        append(page?0:0x643a6797u);
        if(!page)offset+=277;
    }
    archive.insert(archive.end(),compressed.begin(),compressed.end());
    write(file,archive);
    std::array first{TileKey{radianceKey,0,0}};
    {
        VectorIO io(cache.path,false,0,seed);
        require(io.hasRadiance(),"radiance directory");
        io.request(first);
        waitFor([&]{return io.stats().ready==1;},"decode radiance");
        auto t=io.pop();
        require(t && t->ground.size()==lightBytes && t->ground.front()==128 && t->ground.back()==64,
                "radiance mip moments");
        std::array more{TileKey{radianceKey,179,89},TileKey{radianceKey,180,89},TileKey{radianceKey,179,90}};
        io.request(more);
        waitFor([&]{return io.stats().ready==1;},"zero radiance");
        t=io.pop();
        require(t && t->ground.size()==lightBytes && !t->ground[0] && io.stats().hits==2,
                "blank page and geographic bounds");
    }
    archive.back()^=1;
    write(file,archive);
    {
        VectorIO io(cache.path,false,0,seed);
        io.request(first);
        waitFor([&]{return io.stats().failures==1;},"damaged radiance");
        require(!io.pop() && !io.stats().downloads,"corrupt radiance cannot reach GPU");
    }
    archive[191]^=1;
    write(file,archive);
    VectorIO io(cache.path,false,0,seed);
    require(!io.hasRadiance(),"damaged radiance index");
    Camera camera{position(-12,179.99,500),90*rad,-5*rad};
    NightMap chart;
    for(unsigned j=0;j<3;j++) {
        if(j==1)camera.eye=position(-12,-179.99,500);
        if(j==2)camera.eye=position(42,83,500);
        chart.wanted=selectNightTiles(camera,true);
        std::vector<TileKey> missing;
        chart.request(1+j,missing);
        auto count=std::count_if(missing.begin(),missing.end(),[](auto key){return key.z==radianceKey;});
        require(count==(j==1?0:radianceSlots),"radiance cache wraps over dateline");
        for(auto key:missing) chart.receive(key);
        chart.advance(0,true);
        auto pages=chart.table();
        require(chart.matched(true)==radianceSlots && chart.matched()==54,"disjoint lighting queues");
        for (unsigned i=128;i<pages.size();++i) {
            auto p=pages[i];
            require((p.layer&255u)>lightSlots && (p.layer&255u)<=nightSlots &&
                    (p.x&3u)+4*(p.y&3u)==i-128,"radiance atlas address");
        }
    }
}
void canopy() {
    Scratch cache, root;
    auto seed = root.path / "vectors";
    auto path = root.path / "canopy-height.bin";
    TileKey key{14, 926, 7157};
    write(file(seed, key), payload(key, plain));
    auto read = [&] {
        VectorIO io(cache.path, false, 0, seed);
        io.request(std::array{key});
        waitFor([&] { return io.stats().ready == 1; }, "optional canopy poisoned a good tile");
        auto page = io.pop();
        require(page && page->buildings.size() == 1, "lost building during forest reconstruction");
        return std::move(*page);
    };
    auto survey = [&](uint32_t peak) {
        Bytes data{'F', 'C', 'H', '1'};
        auto append = [&](uint32_t n) {
            for (int i = 0; i < 4; ++i)
                data.push_back(uint8_t(n >> (8 * i)));
        };
        append(1);
        append(1);
        append(0);
        append((uint32_t(key.y) << 14) | uint32_t(key.x));
        append(1);
        data.resize(data.size() + CanopyPage::maskBytes, 255);
        append(peak);
        uint32_t crc = 0xffffffffu;
        for (size_t i = 16; i < data.size(); ++i) {
            crc ^= data[i];
            for (int b = 0; b < 8; ++b)
                crc = (crc >> 1) ^ (crc & 1 ? 0xedb88320u : 0u);
        }
        for (int i = 0; i < 4; ++i)
            data[12 + i] = uint8_t(~crc >> (8 * i));
        return data;
    };
    auto empty = read();
    auto valid = survey(34u | (106u << 10) | (61u << 20) | (5u << 28));
    write(path, valid);
    auto observed = read();
    require(empty.trees.empty() && observed.trees.size() == 1 &&
                (observed.trees[0].traits & 255u) == 61 && observed.ground[2] == 238,
            "canopy height or ground cover was lost");
    valid.back() ^= 1;
    write(path, valid);
    require(read().ground == empty.ground, "ignored damaged canopy CRC");
    write(path, survey(0));
    require(read().ground == empty.ground, "accepted zero canopy height");
}

void corruption(){
    Scratch cache,seed;
    TileKey k{14,655,400};
    auto data=zipped;
    data[data.size()-8]^=1; // inner CRC only
    write(file(cache.path,k),payload(k,data));
    VectorIO io(cache.path,false,0);
    std::array requested{k};
    io.request(requested);
    waitFor([&]{return io.stats().failures==1;},"reject corrupt gzip");
    require(!io.pop() && io.stats().downloads==0,"no corrupt page");
    write(file(seed.path,k),payload(k,plain));
    VectorIO fallback(cache.path,false,0,seed.path);
    fallback.request(requested);
    waitFor([&]{return fallback.stats().ready==1;},"fall through bad cache to pack");
    auto page=fallback.pop();
    require(page && page->buildings.size()==1,"plain vector tile");
    auto oversized=zipped;
    oversized.back()=0x7f;
    write(file(cache.path,k),payload(k,oversized));
    VectorIO dec(cache.path,false,0);
    dec.request(requested);
    waitFor([&]{return dec.stats().failures==1;},"bound claimed inflate size");
}
void chartEdges() {
    CityMap m{};
    auto set = [&](unsigned slot, unsigned x, unsigned y, float fade) {
        m.grid[(y & 7) * 8 + (x & 7)] = slot + 1;
        m.counts[slot] = {x,y,0,0};
        m.transform[slot].w = fade;
    };
    m.lakeColors[0][0] = 1;
    set(0,16383,45,1.f);
    set(1,0,45,1.f);
    set(2,0,44,.5f);
    set(3,16375,44,1.f); // Grid alias, not the missing diagonal.
    m.groundBorders();
    auto edges = [&](int i){return m.lakeColors[i][0] >> 1;};
    require((edges(0) & 255u) == 15 && (edges(1) & 15u) == 0 &&
            (m.lakeColors[0][0] & 1u), "shared border across dateline");
    require(((edges(1) >> 8) & 15u) == 8 && ((edges(2) >> 12) & 15u) == 8,
            "ground coverage during page arrival");
    require(((edges(0) >> 19) & 7u) == 7 && ((edges(1) >> 16) & 7u) == 7,
            "shared corner fades for a missing diagonal");
    set(3,16383,44,1.f);
    m.groundBorders();
    require(((edges(0) >> 19) & 7u) == 4 && ((edges(1) >> 16) & 7u) == 4 &&
            ((edges(2) >> 22) & 7u) == 4 && ((edges(3) >> 25) & 7u) == 4,
            "shared corner follows the last arriving page");
}

void oceanFloor() {
    // Same central polygon as plain, this time with a class-tagged water layer.
    for (bool sea : {true, false}) {
        Scratch seed;
        TileKey key{14, 8192, 8192};
        Bytes pbf{26,56,10,5,'w','a','t','e','r',18,26,18,2,0,0};
        pbf.insert(pbf.end(),plain.begin()+14,plain.end()-5);
        pbf.insert(pbf.end(),{26,5,'c','l','a','s','s',34,7,10,5});
        std::string_view kind=sea?"ocean":"river";
        pbf.insert(pbf.end(),kind.begin(),kind.end());
        pbf.insert(pbf.end(),plain.end()-5,plain.end());
        write(file(seed.path,key),payload(key,pbf));
        auto at=decodeVectorTile(key,pbf).origin;
        Camera camera{position(at.lat,at.lon,215)};
        CityStream pages({},false,seed.path,0,{},false);
        waitFor([&] {
            pages.tick(camera,.01,true);
            return pages.upload().has_value();
        }, "read coastal mask");
        auto index=pages.upload()->index;
        CityMap map{};
        auto f=frameOf(camera,1280,720,0.,14.,1,0);
        require(pages.map(f,map) && (map.lakeColors[index][0] & 1u)==unsigned(sea),"coastal page flag");
        require(pages.ground(at,107.,0.)==(sea?0.:107.),"level only explicitly mapped ocean");
        require(pages.ground(at,107.,11700.)==107.,"outside the coastal chart");
        at.lat+=.001;
        require(pages.ground(at,107.,0.)==107.,"preserve a dry shelf on the same page");
    }
}
void workingSet(){
    Scratch seed;
    std::array cameras{Camera{position(11,179.996,500),90*rad,-10*rad},
                       Camera{position(-36,82.61,800),0,-20*rad},
                       Camera{position(35.7,139.78,600),55*rad,-5*rad}};
    for(const auto& cam:cameras)
        for(auto k:selectCityTiles(cam,false))write(file(seed.path,k),payload(k,k.x%2?plain:zipped));
    CityStream pages({},false,seed.path,0,{},true);
    std::array<TileKey,citySlots> layers{};
    std::array<uint64_t,3> picked{};
    int stage=0;
    for(unsigned j:{0,1,2,0}){
        auto cam=cameras[j];
        waitFor([&]{
            pages.tick(cam,.05,true);
            if(auto upload=pages.upload()){
                auto id=upload->index;
                auto tile=upload->tile;
                require(id<citySlots && tile && tile->buildings.size()==1,"upload slot");
                layers[id]=tile->key;
                // A failed acquire keeps this staging page alive, even if
                // the next frame selects an entirely different region.
                pages.tick(cameras[(j+1)%cameras.size()],.2);
                auto again=pages.upload();
                require(again && again->index==id && again->tile==tile,"retry after failed present");
                pages.submitted();
            }
            auto status=pages.stats();
            require(status.loaded==status.evicted+status.resident && status.resident<=citySlots,
                    "bounded replacement");
            require(status.io.ready<=4 && status.io.downloads==0,"offline worker queue");
            CityMap map{};
            auto f=frameOf(cam,1280,720,0.,14.,1,0);
            if(pages.map(f,map)){
                require(f.site.w==4,"active chart");
                for(auto entry:map.grid)if(entry){
                    auto slot=entry-1;
                    require(slot<citySlots,"visible slot");
                    auto m=map.counts[slot];
                    require(layers[slot]==TileKey{14,int(m[0]),int(m[1])},"new transform sees current page");
                    auto tr=map.transform[slot];
                    require(std::abs(tr.x-f.site.x)<14000. && std::abs(tr.y-f.site.y)<14000. &&
                            tr.z>.996f && tr.z<1.004f && tr.w>0 && tr.w<=1,"local chart scale");
                }
            }
            return status.matched==cityWanted;
        },"load full city selection",15s);
        auto s=pages.stats();
        require(s.buildings==cityWanted && s.loaded==cityWanted*unsigned(++stage),"repeated city load");
        auto first=selectCityTiles(cam,false)[0];
        for(auto& e:pages.entries())if(e.key==first && e.tile){
            auto at=e.tile->origin;
            auto eye=position(at.lat,at.lon,500);
            auto hit=pages.intersect(eye,unit(eye)*-1.);
            require(hit && hit->feature && hit->distance<500 && hit->distance>100,"select streamed roof");
            if(picked[j])require(hit->feature==picked[j],"feature survives eviction");
            picked[j]=hit->feature;
        }
        require(picked[j]!=0,"nearest page remains cached");
    }
    pages.tick(tour(5,0),.25);
    require(pages.stats().wanted==0,"stop requesting while in orbit");
}
} // namespace
int main(){
    try{
        selected();
        lightPages();
        radiance();
        canopy();
        corruption();
        chartEdges();
        oceanFloor();
        workingSet();
        std::puts("City cache, retries, wrapping and feature picks passed");
    }catch(const std::exception& e){
        std::fprintf(stderr,"%s\n",e.what());
        return 1;
    }
}
