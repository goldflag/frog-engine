#include "city_stream.hpp"
#include "airside.hpp"
#include "picking.hpp"
#include "manhattan_survey.hpp"
#include "central_park.hpp"
#include "paris.hpp"
#include "rivers.hpp"
#include "inland_water.hpp"
#include <algorithm>
#include <cmath>
namespace frog {
namespace {
constexpr int side = 1 << cityZoom;
bool custom(Geo g) {
    auto p = bayChart(g);
    return std::max(std::abs(p.x), std::abs(p.z)) < 10750.;
}
} // namespace
Geo tileLocation(const VectorTile& tile, Point p) {
    double c = std::cos(tile.origin.lat * rad);
    return {tile.origin.lat - p.z / (radius * rad),
            std::remainder(tile.origin.lon + p.x / (radius * rad * c), 360.), 0.};
}

// Suppress the generic footprint and roof parts before the GPU builds its
// per-page histogram. Work is confined to the few tiles touching a landmark.
void replaceLandmarks(VectorTile& tile) {
    const bool distant = tile.key.z == int(skylineZoom);
    auto remove = [&](auto excluded) {
        size_t n = 0;
        for (size_t i = 0; i < tile.buildings.size(); ++i) {
            if (excluded(tile.buildings[i].center))
                continue;
            if (n != i) {
                tile.buildings[n] = tile.buildings[i];
                if (!distant)
                    tile.identities[n] = tile.identities[i];
            }
            ++n;
        }
        tile.buildings.resize(n);
        if (!distant)
            tile.identities.resize(n);
    };
    if (const auto* airport = airside::nearby(tile.origin)) {
        Vec3 centre = airport->local(tile.origin);
        // Airports have grouped landmarks and a tighter exclusion area
        // than their picking bounds. Skip the rest of the metropolitan area.
        if (std::hypot(centre.x, centre.z) < 1650. + .75 * tile.span)
            remove([&](Float4 b) { return airport->replaces(tileLocation(tile, {b.x, b.z})); });
    }
    if (distant)
        return;
    fitParisCourts(tile);
    fitCentralPark(tile);
    const double parallel=radius*std::cos(tile.origin.lat*rad)*rad;
    for(const auto& site:cityLandmarks()){
        if (site.apron)
            continue;
        double x=std::remainder(site.at.lon-tile.origin.lon,360.)*parallel;
        double z=(tile.origin.lat-site.at.lat)*radius*rad;
        double reach=tile.span*.54+std::hypot(site.east,site.south)+100.;
        if(std::max(std::abs(x),std::abs(z))>reach)continue;
        double c=std::cos(site.angle*rad),s=std::sin(site.angle*rad);
        auto inside=[&](double px,double pz){
            double u=px-x,v=pz-z;
            return std::abs(u*c+v*s)<site.east && std::abs(v*c-u*s)<site.south;
        };
        remove([&](Float4 b) { return b.y >= site.minHeight && inside(b.x, b.z); });
        if(site.crossing){
            std::erase_if(tile.bridges,[&](const BridgeSpan& b){
                return inside((b.begin.x+b.end.x)*.5,(b.begin.z+b.end.z)*.5);
            });
        }
    }
}
bool CityStream::covered(const Sight& site) const{
    // Terminal piers straddle several pages. Their near and skyline
    // proxies have both been removed. Bring the entire apron in together.
    if (site.apron)
        return true;
    auto q=mercator(site.at,cityZoom);
    int i=find({cityZoom,int(q.x),int(q.y)});
    if(i>=0 && slots[i].tile && slots[i].fade>0.)return true;
    // A surveyed parent already excluded this tower from its proxy set.
    if (!ManhattanSurvey::landmark(site))
        return false;
    i = find({skylineZoom, int(q.x) / 2, int(q.y) / 2});
    return i >= 0 && slots[i].tile && slots[i].tile->surveyedSkyline && slots[i].fade > 0.;
}
std::vector<TileKey> selectCityTiles(const Camera& cam, bool bay,int zoom) {
    if(zoom!=int(cityZoom) && zoom!=int(skylineZoom))return {};
    int nside=1<<zoom;
    auto at = geographic(cam.eye);
    if (at.alt >= cityCeiling || std::abs(at.lat) >= 85.05 || (bay && custom(at)))
        return {};
    auto q = mercator(at,zoom);
    struct Candidate {
        double score;
        TileKey key;
    };
    std::array<Candidate, 100> candidates{};
    unsigned n = 0;
    double east = std::sin(cam.yaw), south = -std::cos(cam.yaw);
    double facing = std::max(0., std::cos(cam.pitch));
    // The near ring stays pinned even during a reversal. Look farther along
    // the view axis to prefetch the next blocks before crossing a tile edge.
    int reach=zoom==cityZoom?4:5;
    for (int j = 1-reach; j <= reach; j++)
        for (int i = 1-reach; i <= reach; i++) {
            int x = int(std::floor(q.x)) + i, y = int(std::floor(q.y)) + j;
            if (y < 0 || y >= nside)
                continue;
            double dx = x + .5 - q.x, dz = y + .5 - q.y;
            double along = (dx * east + dz * south) * facing;
            double r = std::hypot(dx, dz);
            double score = r - .45 * along * smooth(.72, 2.1, r);
            if(zoom==skylineZoom)score-=.14*along;
            candidates[n++] = {score, {zoom,(x+nside)&(nside-1),y}};
        }
    std::sort(candidates.begin(), candidates.begin() + n, [](auto a, auto b) {
        if (a.score != b.score)
            return a.score < b.score;
        return a.key.y == b.key.y ? a.key.x < b.key.x : a.key.y < b.key.y;
    });
    std::vector<TileKey> keys;
    for (unsigned i = 0; i < std::min(n,zoom==cityZoom?cityWanted:skylineWanted); i++)
        keys.push_back(candidates[i].key);
    return keys;
}

CityStream::CityStream(const std::filesystem::path& cache, bool online, const std::filesystem::path& seed,
                       uint64_t budget, Terrain world, bool trees)
    : terrain(world), forests(trees), io(cache, online, budget, seed) {
}
int CityStream::find(TileKey k) const {
    for(int i=k.z==cityZoom?0:int(citySlots);i<(k.z==cityZoom?int(citySlots):int(allCitySlots));i++)
        if (slots[i].key == k)
            return i;
    return -1;
}

void CityStream::request() {
    std::vector<TileKey> missing;
    for (auto key : wanted) {
        int i = find(key);
        if (i >= 0)
            slots[i].touched = frame;
    }
    for (auto key : wanted) {
        int i = find(key);
        if (i < 0) {
            // Reserve slots in selection order, never worker completion order.
            // Even coplanar triangles therefore have repeatable depth ties.
            auto split=slots.begin()+citySlots;
            auto slot = std::min_element(key.z==cityZoom ? slots.begin():split,key.z==cityZoom?split:slots.end(),
                                         [](const auto& a, const auto& b) { return a.touched < b.touched; });
            if (slot->tile)
                ++state.evicted;
            *slot = {};
            slot->key = key;
            slot->touched = frame;
            i = int(slot - slots.begin());
        }
        if (!slots[i].tile)
            missing.push_back(key);
    }
    lights.request(frame, missing);
    io.request(missing);
}
void CityStream::tick(const Camera& cam, double seconds, bool immediate, bool night) {
    // A failed swapchain acquisition keeps the pending page until resubmission.
    if (pending)
        return;
    ++frame;
    rescan -= seconds;
    if (frame == 1 || rescan <= 0 || immediate || seconds == 0.) {
        auto keys = selectCityTiles(cam, !terrain.bay.empty());
        if(!keys.empty()){
            auto distance=selectCityTiles(cam,!terrain.bay.empty(),skylineZoom);
            keys.insert(keys.end(),distance.begin(),distance.end());
        }
        bool retry = rescan <= 0;
        auto network = night ? selectNightTiles(cam,io.hasRadiance()) : std::vector<TileKey>{};
        if (keys != wanted || network != lights.wanted || retry) {
            lights.wanted = std::move(network);
            wanted = std::move(keys);
            request();
            rescan = .125;
        }
    }
    if (auto tile = io.pop()) {
        if (nightLayer(tile->key.z)) {
            int layer = lights.receive(tile->key, std::move(tile->lightSources));
            if (layer >= 0) {
                lightUpload = std::move(*tile);
                pending = CityUpload{allCitySlots + unsigned(layer), &lightUpload};
            }
        } else if (int i = find(tile->key); i >= 0 && !slots[i].tile) {
            auto& e = slots[i];
            if (!forests)
                tile->trees.clear();
            for (auto& b : tile->buildings) {
                ++e.count[b.bin];
                if (std::abs(b.equipment.z) > 1.7f)
                    ++e.count[15];
            }
            if (i<int(citySlots) && riverDatum(tile->origin).y>0 && !tile->ground.empty()) {
                // Cache mip two of the water channel for the many ground
                // probes made by local traffic. Match the 2x2 GPU reductions.
                constexpr int n=vectorGroundSide, m=n/4;
                e.shore.resize(m*m+(m/4)*(m/4));
                for(int y=0;y<m;++y) for(int x=0;x<m;++x) {
                    int sum=0;
                    for(int dy=0;dy<4;++dy) for(int dx=0;dx<4;++dx)
                        sum+=tile->channels[(4*y+dy)*n+4*x+dx];
                    e.shore[y*m+x]=uint8_t((sum+8)/16);
                }
                // One wider filter feathers the terrace into the terrain
                // over the next block instead of producing a sharp ledge.
                for(int y=0;y<m/4;++y) for(int x=0;x<m/4;++x) {
                    int sum=0;
                    for(int dy=0;dy<4;++dy) for(int dx=0;dx<4;++dx)
                        sum+=e.shore[(4*y+dy)*m+4*x+dx];
                    e.shore[m*m+y*(m/4)+x]=uint8_t((sum+8)/16);
                }
            }
            e.tile = std::make_unique<VectorTile>(std::move(*tile));
            pending = CityUpload{unsigned(i), e.tile.get()};
            ++state.loaded;
        }
    }
    lights.advance(seconds, immediate);
    for (auto& e : slots) {
        if (e.tile)
            e.fade = immediate ? 1.f : std::min(1.f, e.fade + float(std::max(0., seconds) * 2.4));
    }
}
CityStatus CityStream::stats() const {
    auto s = state;
    s.io = io.stats();
    s.wanted = unsigned(wanted.size());
    s.lights = lights.matched();
    s.radiance = lights.matched(true);
    s.radianceWanted = unsigned(std::count_if(lights.wanted.begin(),lights.wanted.end(),
                                             [](auto k){return k.z==radianceKey;}));
    s.lightsWanted = unsigned(lights.wanted.size())-s.radianceWanted;
    for (auto& e : slots)
        if (e.tile) {
            s.resident++;
            if (std::find(wanted.begin(), wanted.end(), e.key) != wanted.end()) {
                s.matched++;
                if(e.key.z==skylineZoom){
                    ++s.backdrop;
                    s.blocks+=unsigned(e.tile->buildings.size());
                } else s.buildings += unsigned(e.tile->buildings.size());
                s.trees += unsigned(e.tile->trees.size());
            }
        }
    s.uploads = pending ? 1 : 0;
    return s;
}
const WaterTable& CityStream::waterTable() const {
    uint64_t pages=state.loaded+state.evicted;
    uint64_t elevation=terrain.pages?terrain.pages->revision():0;
    if(pages!=waterPages || elevation!=waterElevation){
        resolveLakes(slots,terrain,levels,&colors);
        waterPages=pages;
        waterElevation=elevation;
    }
    return levels;
}

double CityStream::lakeDatum(Geo at, double distance) const {
    // Ask for the surface beneath the crossing. A nonzero range keeps
    // a walkable deck from feeding its own height back into this lookup.
    distance = std::max(distance, 1.);
    return ground(at, terrain.surface(at, distance), distance);
}

double CityStream::ground(Geo at, double height, double distance) const {
    const auto datum = riverDatum(at);
    if (distance >= 11000. || std::abs(at.lat)>=85.05)
        return height;
    height = airside::grade(at, distance, height);
    auto p = mercator(at, cityZoom);
    int i = find({cityZoom, int(p.x), int(p.y)});
    if (i < 0 || !slots[i].tile || slots[i].fade <= 0)
        return height;
    const auto& e = slots[i];
    if (e.tile->ground.empty())return height;
    double fade=e.fade * (1. - smooth(6500., 11000., distance));
    if(!e.tile->lakes.empty())
        height=std::lerp(height,lakeGround(*e.tile,waterTable()[i],p.x-int(p.x),p.y-int(p.y),height),fade);
    if (distance < .5)
        if (auto walk = centralParkWalk(at))
            return std::lerp(height, lakeDatum(walk->lake, 1.) + walk->height, fade);
    if (datum.y <= 0. ? (!e.tile->ocean || height <= 0.) : height >= datum.x + 80.)
        return height;
    auto filtered=[&](const auto& mask, int n, int stride, int channel) {
        double x = std::clamp((p.x - int(p.x)) * n - .5, 0., n - 1.);
        double y = std::clamp((p.y - int(p.y)) * n - .5, 0., n - 1.);
        int col = std::min(int(x), n - 2), row = std::min(int(y), n - 2);
        auto sample = [&](int r) {
            auto index = stride*(r*n + col) + channel;
            return std::lerp(double(mask[index]), double(mask[index+stride]), x-col);
        };
        return std::lerp(sample(row), sample(row+1), y-row) / 255.;
    };
    if (datum.y <= 0.) {
        // On the ocean side of some steep coasts, every level of the
        // elevation mosaic reports land well above zero. The blue channel
        // distinguishes the open sea from inland water on the same page.
        double wet = filtered(e.tile->ground, vectorGroundSide, 4, 1);
        double shelter = filtered(e.tile->ground, vectorGroundSide, 4, 2);
        return height * (1. - fade * smooth(.08, .55, wet - 1.5 * shelter));
    }
    double wet = filtered(e.tile->channels,vectorGroundSide,1,0);
    double broad = e.shore.empty() ? wet : filtered(e.shore,vectorGroundSide/4,1,0);
    constexpr int m=vectorGroundSide/4;
    double wide=e.shore.empty()?wet:filtered(e.shore,m/4,1,m*m);
    double terrace=std::lerp(height,datum.x+datum.w-.14,
                             std::max(smooth(.025,.19,broad),smooth(.073,.37,wide)));
    double bed=std::lerp(terrace,double(datum.x),smooth(.06,.52,wet));
    double surface = std::lerp(height, bed, datum.y * fade);
    // A walk can be several metres above the water mask that supports
    // it. Ask the same geometry that renders this bank at the camera.
    if (distance < .5 && surface < datum.x + datum.w + .2)
        return banks.floor(slots, at, datum, surface);
    return surface;
}

// A tile border must have the same weight on either side, including
// corners where the diagonal page is absent. Store the missing fraction
// to keep the fast path (all neighbours resident) at zero. The last bits
// cost no additional space in the minimum-size Vulkan uniform buffer.
void CityMap::groundBorders() {
    for (unsigned i = 0; i < citySlots; ++i) {
        float here = transform[i].w;
        if (here == 0.)
            continue;
        auto common = [&](int dx, int dy) {
            unsigned x = unsigned(int(counts[i][0]) + dx) & (side - 1);
            unsigned y = unsigned(int(counts[i][1]) + dy);
            unsigned k = grid[(y & 7) * 8 + (x & 7)];
            if (!k || counts[k - 1][0] != x || counts[k - 1][1] != y)
                return 0.f;
            return std::min(here, transform[k - 1].w);
        };
        float edges[] = {common(-1,0), common(1,0), common(0,-1), common(0,1)};
        uint32_t bits = lakeColors[i][0] & 1u;
        for (unsigned j = 0; j < 4; ++j) {
            int dx = (j & 1) ? 1 : -1;
            int dy = (j & 2) ? 1 : -1;
            float corner = std::min({edges[j & 1], edges[2 + j / 2], common(dx,dy)});
            bits |= uint32_t(.5f + 15.f * (1.f - edges[j])) << (1 + 4 * j);
            bits |= uint32_t(.5f + 7.f * (1.f - corner)) << (17 + 3 * j);
        }
        lakeColors[i][0] = bits;
    }
}

bool CityStream::map(Frame& f, CityMap& map) {
    displayedTime = f.forwardTime.w;
    auto eye = geographic(f.camera);
    if (eye.alt >= cityCeiling || std::abs(eye.lat) >= 85.05 || (!terrain.bay.empty() && custom(eye)))
        return false;
    map.water = riverDatum(eye);
    map.apron = airside::chart(eye);
    map.lakes = waterTable();
    map.lakeColors = colors;
    auto q = mercator(eye, cityZoom);
    double anchorLat = std::round(eye.lat * 20) / 20., anchorLon = std::round(eye.lon * 20) / 20.;
    if((f.site.w==2. || f.site.w==3.) && std::max(std::abs(f.site.x),std::abs(f.site.y))<11100.f){
        anchorLat=f.site.w==2.?centerLat:fujiLat;
        anchorLon=f.site.w==2.?centerLon:fujiLon;
    }
    double scale = radius * std::cos(anchorLat * rad);
    bool found = false;
    for (size_t i = 0; i < citySlots; i++) {
        const auto& e = slots[i];
        if (!e.tile)
            continue;
        auto key = e.key;
        double dx = std::remainder(key.x + .5 - q.x, double(side)), dy = key.y + .5 - q.y;
        if (std::abs(dx) > 4.6 || std::abs(dy) > 4.6)
            continue;
        float fade = float(e.fade * (1. - smooth(14500., cityCeiling, eye.alt)) *
                           (1. - smooth(3.7, 5., std::hypot(dx, dy))));
        if (fade <= 0)continue;
        auto index = (key.y & 7) * 8 + (key.x & 7);
        if (auto existing = map.grid[index]) {
            const auto& other = slots[existing - 1];
            double ax = std::remainder(other.key.x + .5 - q.x, double(side)), ay = other.key.y + .5 - q.y;
            if (ax * ax + ay * ay < dx * dx + dy * dy)
                continue;
            map.counts[existing-1]={};
            map.transform[existing-1]={};
        }
        auto& tile = *e.tile;
        double x = std::remainder(tile.origin.lon - anchorLon, 360.) * scale * rad;
        double z = (anchorLat - tile.origin.lat) * radius * rad;
        map.transform[i] = {float(x), float(z), float(scale / (radius * std::cos(tile.origin.lat * rad))),
                            fade};
        map.counts[i] = {unsigned(key.x), unsigned(key.y), unsigned(tile.buildings.size()),
                         unsigned(tile.trees.size())};
        // Colour zero is reserved. Skip the mask fetch on inland terrain.
        map.lakeColors[i][0] = tile.ocean;
        map.grid[index] = uint32_t(i + 1);
        found = true;
    }
    for(unsigned i=citySlots;i<allCitySlots;i++){
        const auto& e=slots[i];
        if(!e.tile || e.tile->buildings.empty())continue;
        auto key=e.key;
        double dx=std::remainder(key.x+.5-q.x*.5,double(side/2)),dy=key.y+.5-q.y*.5;
        double fade=e.fade*(1.-smooth(14500.,cityCeiling,eye.alt))*
                    (1.-smooth(3.2,5.5,std::hypot(dx,dy)));
        if(fade<=0.)continue;
        auto child=[&](int col,int row){
            unsigned x=key.x*2+col,y=key.y*2+row;
            auto index=map.grid[8*(y&7)+(x&7)];
            if(!index || map.counts[index-1][0]!=x || map.counts[index-1][1]!=y)return 0.f;
            return map.transform[index-1].w;
        };
        Float4 mask{child(0,0),child(1,0),child(0,1),child(1,1)};
        if(std::min({mask.x,mask.y,mask.z,mask.w})>=1.f)continue;
        auto& tile=*e.tile;
        double x=std::remainder(tile.origin.lon-anchorLon,360.)*scale*rad;
        double z=(anchorLat-tile.origin.lat)*radius*rad;
        map.detail[i-citySlots]=mask;
        map.transform[i]={float(x),float(z),float(scale/(radius*std::cos(tile.origin.lat*rad))),float(fade)};
        map.counts[i]={unsigned(key.x),unsigned(key.y),unsigned(tile.buildings.size()),0};
        found=true;
    }
    // A cold cache still has the surveyed airport and runway table.
    // Activate the chart close to the field while the MVT pages arrive.
    if (!found && (map.apron.w == 0.f || std::hypot(map.apron.x, map.apron.y) > 10600.f))
        return false;
    map.groundBorders();
    map.reflection=reflectionPlane(slots,map,f);
    auto pins=cityLandmarks();
    for(size_t i=0;i<pins.size();++i) {
        const auto& p=pins[i];
        if(std::abs(p.at.lat-eye.lat)>.12 || !covered(p))continue;
        double x=std::remainder(p.at.lon-anchorLon,360.)*scale*rad;
        double z=(anchorLat-p.at.lat)*radius*rad;
        double dist=std::hypot(x-(eye.lon-anchorLon)*scale*rad,z-(anchorLat-eye.lat)*radius*rad);
        if(dist>9600.)continue;
        double base = p.apron ? p.apron : p.lake ? lakeDatum(*p.lake, dist)
                      : p.crossing ? riverDatum(p.at).x : terrain.surface(p.at, dist);
        map.landmarks[i]={float(x),float(base),float(z),float(scale/(radius*std::cos(p.at.lat*rad)))};
    }
    f.site = {float((eye.lon - anchorLon) * scale * rad), float((anchorLat - eye.lat) * radius * rad),
              float(scale), 4.f};
    return true;
}
std::optional<ObjectHit> CityStream::intersect(Vec3 eye, Vec3 dir) const {
    auto g = geographic(eye);
    if (terrain.objects && !terrain.bay.empty() && custom(g))
        return terrain.objects->intersect(eye, dir);
    if (g.alt >= cityCeiling)
        return {};
    std::optional<ObjectHit> closest;
    for(const auto& p:cityLandmarks()){
        if(std::abs(p.at.lat-g.lat)>.12 || !covered(p))continue;
        std::optional<double> level;
        if (p.apron)
            level = p.apron;
        if (p.lake) {
            double east = (g.lon-p.at.lon) * rad * radius * std::cos(g.lat*rad);
            level = lakeDatum(*p.lake, std::hypot(east, (g.lat-p.at.lat)*rad*radius));
        }
        auto hit=pickLandmark(p,terrain,eye,dir,displayedTime,level);
        if(hit && (!closest||hit->distance<closest->distance))closest=hit;
    }
    for (const auto& e : slots) {
        if (e.key.z!=cityZoom || !e.tile || e.fade <= 0)
            continue;
        auto hit = pickVectorTile(*e.tile, terrain, eye, dir);
        if (hit && (!closest || hit->distance < closest->distance))
            closest = hit;
    }
    return closest;
}
} // namespace frog
