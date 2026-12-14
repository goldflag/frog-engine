#include "tile_io.hpp"
#include "regional_tiles.hpp"
#include <src/webp/decode.h>
#include "regions.hpp"
#include "city_stream.hpp"
#include "park_survey.hpp"
#include "manhattan_survey.hpp"
#include "inland_water.hpp"
#include "observations.hpp"
#include "world.hpp"
#include <string_view>
#include <type_traits>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#else
#include <curl/curl.h>
#endif

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#define STBI_NO_STDIO
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_LINEAR
#define STBI_MAX_DIMENSIONS 256
#if defined(__ARM_NEON)
#define STBI_NEON
#endif
#include "../third_party/stb_image.h"
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

namespace frog {
// A few high-detail Terrarium tiles have an integral positive fill
// above the ocean, with extreme negative interpolation errors around its
// perimeter. Identify a connected patch using the original 24-bit data.
// A flat field or a lake by itself is insufficient evidence of a void.
void TilePixels::maskCoastalFill(std::span<const uint8_t> terrain) {
    constexpr int pixels = 256*256;
    if (key.z<14 || terrain.size()!=3*pixels || rgba.size()!=4*pixels)
        return;
    auto whole=[&](int i){ return terrain[3*i]*256+terrain[3*i+1]-32768; };
    std::array<int,513> samples{};
    int underwater=0;
    for(int i=0;i<pixels;i++){
        int h=whole(i);
        if(h< -6)++underwater;
        if(h>0 && h<int(samples.size()) && !terrain[3*i+2])++samples[h];
    }
    auto mode=std::max_element(samples.begin(),samples.end());
    if(underwater<4 || *mode<96)return;
    int fill=int(mode-samples.begin());
    std::vector<uint8_t> distance(pixels,255);
    std::vector<int> cells;
    auto neighbors=[](int i,auto visit){
        if(i%256)visit(i-1);
        if(i%256<255)visit(i+1);
        if(i>=256)visit(i-256);
        if(i<pixels-256)visit(i+256);
    };
    auto match=[&](int i){return whole(i)==fill && !terrain[3*i+2];};
    std::vector<int> region;
    for(int i=0;i<pixels;i++){
        if(distance[i]!=255 || !match(i))continue;
        region.clear();
        region.push_back(i);
        distance[i]=254;
        int jumps=0;
        for(size_t j=0;j<region.size();j++){
            neighbors(region[j],[&](int k){
                if(whole(k)< -6)++jumps;
                if(distance[k]==255 && match(k)){
                    distance[k]=254;
                    region.push_back(k);
                }
            });
        }
        if(region.size()<96 || jumps<4)continue;
        for(int k:region)distance[k]=0;
        cells.insert(cells.end(),region.begin(),region.end());
    }
    if(cells.empty())return;
    // Feather the rim into the next available level. Discard the samples
    // immediately touching the void before any bilinear or slope filtering.
    size_t begin=0;
    for(uint8_t d=1;d<=6;++d){
        size_t end=cells.size();
        for(size_t j=begin;j<end;j++)
            neighbors(cells[j],[&](int k){
                if(distance[k]>d){
                    distance[k]=d;
                    cells.push_back(k);
                }
            });
        begin=end;
    }
    masked=true;
    for(int i=0;i<pixels;++i)
        rgba[4*i+3]=uint8_t(.5+255*smooth(2.,7.,distance[i]));
}

double TilePixels::confidence(double u, double v) const {
    if(!masked)return 1.;
    double x=std::clamp(u*256.-.5,0.,255.), y=std::clamp(v*256.-.5,0.,255.);
    int i=std::min(254,int(x)), j=std::min(254,int(y));
    auto row=[&](int r){
        auto k=4*(r*256+i)+3;
        return std::lerp(double(rgba[k]),double(rgba[k+4]),x-i);
    };
    return std::lerp(row(j),row(j+1),y-j)/255.;
}

// Some high-zoom Terrarium pages contain adjacent overshoots and undershoots
// of hundreds of metres on otherwise level ground. Only correct samples near
// such pairs. Retain cliffs, isolated summits and the unmodified disk record.
void TilePixels::repairElevationSpikes(std::span<const uint8_t> terrarium) {
    if (key.z < 11 || heights.size() != 256 * 256)
        return;
    constexpr int radius = 6;
    constexpr int jump = 160 * unitsPerMetre;
    bool signedInput = terrarium.size() == 3 * heights.size();
    auto negative = [&](int i) {
        // The decoded page clips at sea level. A paired undershoot in
        // the source would disappear completely on a low island.
        if (!signedInput || heights[i])
            return 0;
        return (int(terrarium[3*i])*256 + terrarium[3*i+1] - 32768) * unitsPerMetre;
    };
    std::vector<std::pair<int, uint16_t>> fixes;
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            int index = y * 256 + x;
            int h = heights[index];
            if ((x == 255 || std::abs(h - heights[index + 1]) < jump) &&
                (x == 0 || std::abs(h - heights[index - 1]) < jump) &&
                (y == 255 || std::abs(h - heights[index + 256]) < jump) &&
                (y == 0 || std::abs(h - heights[index - 256]) < jump))
                continue;
            constexpr int side = 2 * radius + 1;
            std::array<uint16_t, side * side> patch;
            auto next = patch.begin();
            int lo = std::max(0,x-radius), hi = std::min(255,x+radius);
            int first = std::max(0,y-radius), last = std::min(255,y+radius);
            for (int row = first; row <= last; ++row)
                next = std::copy_n(heights.data() + row*256 + lo, hi-lo+1, next);
            int low = *std::min_element(patch.begin(),next);
            int high = *std::max_element(patch.begin(),next);
            if (low == 0 && high > jump)
                for (int row = first; row <= last; ++row)
                    for (int col = lo; col <= hi; ++col)
                        low = std::min(low,negative(row*256+col));
            if (high - low < 850 * unitsPerMetre)
                continue;
            std::sort(patch.begin(), next);
            size_t count = size_t(next-patch.begin());
            int mid = patch[count / 2];
            if (patch[count * 3 / 4] - patch[count / 4] < 100 * unitsPerMetre &&
                mid - low > 300 * unitsPerMetre && high - mid > 300 * unitsPerMetre &&
                std::abs(h - mid) > 135 * unitsPerMetre)
                fixes.emplace_back(index, uint16_t(mid));
        }
    }
    for (auto [index, h] : fixes)
        heights[index] = h;
}

namespace {
namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using Bytes = std::vector<uint8_t>;
using Span = std::span<const uint8_t>;
struct Surveys {
    Span city;
    CanopyPage canopy;
};

constexpr size_t maxJobs = 512;
constexpr size_t maxVectorBody = 4 * 1024 * 1024;
constexpr size_t maxBody = 512 * 1024;
constexpr size_t headerSize = 28;
constexpr size_t maxReliefBody = 1024 * 1024;

bool valid(TileKey k) {
    if (k.z < 6 || k.z > aerialMax || k.x < 0 || k.x >= (1 << k.z) || k.y < 0 || k.y >= (1 << k.z))
        return false;
    return k.layer == TileLayer::Base ? k.z <= 15 : surveySource(k) != SurveySource::None;
}

struct Hash {
    size_t operator()(TileKey k) const {
        // Nearby tiles share rows. Mix before indexing even a power-of-two bucket count.
        uint64_t packed =
            (uint64_t(k.layer) << 46) | (uint64_t(k.z) << 40) | (uint64_t(k.x) << 20) | uint32_t(k.y);
        return (uint64_t(packed) * 0x9e3779b97f4a7c15ull) >> 32;
    }
};

// Pair the two compressed responses in one file. The key catches misplaced files, the
// checksum catches partial downloads and damaged data before passing them to a decoder.
uint32_t checksum(Span data) {
    uint32_t sum = 2166136261u;
    for (auto b : data)
        sum = (sum ^ b) * 16777619u;
    return sum;
}

uint32_t read32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

void write32(uint8_t* p, uint32_t value) {
    for (int i = 0; i < 4; ++i)
        p[i] = uint8_t(value >> (8 * i));
}

// Optional continuous terrain estimate in Mercator z13 pixel coordinates.
// A scan including elevated roads and roofs is a poor foundation for a
// second 3D city. Apply on the worker before CPU and GPU heights diverge.
// The cached image and original elevation record stay byte-for-byte intact.
class UrbanGround {
    static constexpr int side = 1024;
    static constexpr size_t record = 8 + 2 * side * side;
    Bytes bytes;
  public:
    void load(const fs::path& seed) {
        if (seed.empty())
            return;
        std::ifstream in(seed / "grade.bin", std::ios::binary);
        std::array<uint8_t,12> head{};
        if (!in.read(reinterpret_cast<char*>(head.data()), head.size()) ||
            std::string_view(reinterpret_cast<char*>(head.data()),4)!="FGD1")
            return;
        auto count = read32(head.data()+4);
        if (!count || count > 16) return;
        bytes.resize(count*record);
        if (!in.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(bytes.size())) ||
            in.peek()!=std::char_traits<char>::eof() || checksum(bytes)!=read32(head.data()+8))
            bytes.clear();
    }
    void apply(TilePixels& page) const {
        auto [z, x, y, layer] = page.key;
        if (bytes.empty() || z < 10 || z > 15 || page.heights.size()!=256*256)
            return;
        const float step = 8.f / float(1 << (z-10));
        // Step in z13 pixels per source pixel is exactly 2^(13-z).
        for (size_t p=0;p<bytes.size();p+=record) {
            auto* q = bytes.data()+p;
            float west = float(x*256)*step - float(read32(q));
            float north = float(y*256)*step - float(read32(q+4));
            if (west>=side || north>=side || west+256*step<=0 || north+256*step<=0)
                continue;
            auto sample = [&](int col, int row) {
                auto* v = q+8+2*(row*side+col);
                return float(v[0]+256*v[1]);
            };
            for(int j=0;j<256;j++){
                float v=north+(j+.5f)*step-.5f;
                if (v<=0 || v>=side-1) continue;
                int row=int(v);
                float dy=std::min(v,side-1-v);
                for(int i=0;i<256;i++){
                    float u=west+(i+.5f)*step-.5f;
                    if (u<=0 || u>=side-1) continue;
                    int col=int(u);
                    auto a=std::lerp(sample(col,row),sample(col+1,row),u-col);
                    auto b=std::lerp(sample(col,row+1),sample(col+1,row+1),u-col);
                    float h=std::lerp(a,b,v-row);
                    float t=std::min(1.f,std::min({u,side-1-u,dy})/109.f);
                    float w=t*t*(3.f-2.f*t)*(z==10?.54f:1.f);
                    auto& orig=page.heights[j*256+i];
                    orig=uint16_t(std::lerp(float(orig),h,w)+.5f);
                }
            }
        }
    }
};

bool decode(Span jpg, Span png, TilePixels& out, Surveys) {
    if (out.key.layer == TileLayer::Elevation) {
        // Reject animations, lossy WebP and oversized images before decoding.
        WebPBitstreamFeatures info{};
        if (!jpg.empty() || png.empty() || png.size() > maxReliefBody ||
            WebPGetFeatures(png.data(), png.size(), &info) != VP8_STATUS_OK || info.width != reliefWidth ||
            info.height != reliefWidth || info.has_animation || info.format != 2)
            return false;
        Bytes rgb(3 * reliefPixels);
        if (!WebPDecodeRGBInto(png.data(), png.size(), rgb.data(), rgb.size(), 3 * reliefWidth))
            return false;
        out.heights.resize(reliefPixels);
        // The separate R16 array uses eighths of a metre (range 0–8191 m).
        for (int i = 0; i < reliefPixels; ++i) {
            int m = rgb[3 * i] * 256 + rgb[3 * i + 1] - 32768;
            out.heights[i] = uint16_t(std::clamp(8 * m + (rgb[3 * i + 2] + 16) / 32, 0, 65535));
        }
        return true;
    }
    // EOX can return indexed PNG over the ocean, including for .jpg requests.
    auto isPng = [](Span s) {
        return s.size() >= 32 && read32(s.data()) == 0x474e5089u &&
               read32(s.data() + s.size() - 8) == 0x444e4549u;
    };
    // ArcGIS ImageServer can append a zlib-compressed one-bit coverage
    // mask and a little-endian JPEG length. Validate both before decoding.
    std::array<uint8_t, 256 * 256 / 8> mask;
    bool hasMask = false;
    if (out.key.layer == TileLayer::Aerial && jpg.size() >= 8 && jpg[0] == 0xff &&
        !(jpg[jpg.size() - 2] == 0xff && jpg.back() == 0xd9)) {
        size_t len = read32(jpg.data() + jpg.size() - 4);
        if (len < 4 || len >= jpg.size() - 4 ||
            stbi_zlib_decode_buffer(reinterpret_cast<char*>(mask.data()), int(mask.size()),
                                    reinterpret_cast<const char*>(jpg.data() + len),
                                    int(jpg.size() - len - 4)) != int(mask.size()))
            return false;
        jpg = jpg.first(len);
        hasMask = true;
    }
    bool isJpeg = jpg.size() >= 4 && jpg[0] == 0xff && jpg[1] == 0xd8 && jpg[jpg.size() - 2] == 0xff &&
                  jpg.back() == 0xd9;
    if ((!isJpeg && !isPng(jpg)) || (out.key.layer == TileLayer::Aerial ? !png.empty() : !isPng(png)))
        return false;
    auto image = [](Span data, int channels) {
        int w{}, h{};
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load_from_memory(data.data(), int(data.size()), &w, &h, nullptr, channels), stbi_image_free);
        if (w != 256 || h != 256)
            pixels.reset();
        return pixels;
    };
    auto photo = image(jpg, STBI_rgb_alpha);
    if (!photo)
        return false;
    out.rgba.assign(photo.get(), photo.get() + 256 * 256 * 4);
    if (out.key.layer == TileLayer::Aerial) {
        // Black fill outside a survey must not obscure a valid parent.
        unsigned covered = 0;
        for (size_t i = 0; i < out.rgba.size(); i += 4) {
            if (hasMask ? !(mask[i / 32] & (0x80 >> ((i / 4) & 7)))
                        : std::max({out.rgba[i], out.rgba[i + 1], out.rgba[i + 2]}) < 5)
                out.rgba[i + 3] = 0;
            covered += out.rgba[i + 3] != 0;
        }
        return covered > 0;
    }
    auto terrain = image(png, STBI_rgb);
    if (!terrain)
        return false;
    out.heights.resize(256 * 256);
    const auto* p = terrain.get();
    for (auto& height : out.heights) {
        // Keep sub-metre slopes without widening the CPU or GPU page. Bound
        // extreme values to the same interval used by terrain patch culling.
        constexpr int scale = TilePixels::unitsPerMetre;
        int metres = int(p[0]) * 256 + p[1] - 32768;
        int fraction = (p[2] * scale + 128) / 256;
        height = uint16_t(std::clamp(metres * scale + fraction, 0, int(maxRelief) * scale));
        p += 3;
    }
    out.maskCoastalFill({terrain.get(),3*256*256});
    out.repairElevationSpikes({terrain.get(),3*256*256});
    return true;
}

// Tile and weather payloads share bounded gzip expansion and a CRC check.
uint32_t crc32(Span bytes) {
    static constexpr auto table = [] {
        std::array<uint32_t, 256> values{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t b = i;
            for (int j = 0; j < 8; j++)
                b = (b >> 1) ^ (b & 1 ? 0xedb88320u : 0u);
            values[i] = b;
        }
        return values;
    }();
    uint32_t sum = 0xffffffffu;
    for (auto b : bytes)
        sum = table[(sum ^ b) & 255] ^ (sum >> 8);
    return ~sum;
}

// Optional FCH1 pages of canopy maxima. Both vector workers share one
// immutable copy. An invalid pack leaves every tile on polygon inference.
class CanopySurvey {
    struct Page {
        uint32_t key, begin, end;
    };
    std::vector<Page> pages;
    Bytes woodland;
    std::vector<uint32_t> records;

  public:
    void open(const fs::path& path) {
        std::array<uint8_t, 16> h{};
        std::ifstream input(path, std::ios::binary);
        if (!input.read(reinterpret_cast<char*>(h.data()), h.size()) ||
            std::string_view(reinterpret_cast<char*>(h.data()), 4) != "FCH1")
            return;
        uint32_t count = read32(&h[4]), total = read32(&h[8]);
        if (!count || count > 4096 || total > std::min(4'000'000u, count * maxVectorTrees))
            return;
        uint32_t offset = (8 + CanopyPage::maskBytes) * count;
        Bytes data(offset + 4 * total);
        if (!input.read(reinterpret_cast<char*>(data.data()), std::streamsize(data.size())) ||
            input.peek() != std::char_traits<char>::eof() || crc32(data) != read32(&h[12]))
            return;
        std::vector<Page> index;
        std::vector<uint32_t> crowns;
        crowns.reserve(total);
        uint32_t start = 0;
        for (uint32_t p = 0; p < count; ++p) {
            uint32_t key = read32(&data[8 * p]), end = read32(&data[8 * p + 4]);
            if (key >= (1u << 28) || (p && key <= index.back().key) || end < start ||
                end > total || end - start > maxVectorTrees)
                return;
            for (uint32_t i = start; i < end; ++i) {
                uint32_t v = read32(&data[offset + 4 * i]);
                uint32_t height = (v >> 20) & 255u;
                if ((v >> 31) || height < 8 || height > 231 ||
                    (i > start && (v & 0xfffffu) <= (crowns.back() & 0xfffffu)))
                    return;
                crowns.push_back(v);
            }
            index.push_back({key, start, end});
            start = end;
        }
        if (start == total) {
            woodland.assign(data.begin() + 8 * count, data.begin() + offset);
            pages = std::move(index);
            records = std::move(crowns);
        }
    }

    CanopyPage page(TileKey k) const {
        if (k.z != 14)
            return {};
        uint32_t key = (uint32_t(k.y) << 14) | uint32_t(k.x);
        auto it = std::lower_bound(pages.begin(), pages.end(), key,
                                   [](Page a, uint32_t b) { return a.key < b; });
        if (it == pages.end() || it->key != key)
            return {};
        auto first = size_t(it - pages.begin()) * CanopyPage::maskBytes;
        return {Span(woodland).subspan(first, CanopyPage::maskBytes),
                std::span<const uint32_t>(records).subspan(it->begin, it->end - it->begin)};
    }
};

// Only the small, checked directory of the topobathymetric survey
// stays resident. A worker merges one tile with the regular terrain and
// releases the delta planes before publishing either the CPU or GPU copy.
class CoastalRelief {
    static constexpr size_t pixels=256*256;
    struct Record {
        uint32_t offset, bytes, crc;
    };
    std::unordered_map<TileKey,Record,Hash> index;
    fs::path file;
    bool hasColour{}, fineDepth{};

  public:
    void open(const fs::path& source, bool optical = false) {
        std::ifstream in(source, std::ios::binary | std::ios::ate);
        if (!in) return;
        auto size=in.tellg();
        std::array<uint8_t,16> header{};
        if (!in.seekg(0) || !in.read(reinterpret_cast<char*>(header.data()),header.size()) ||
            (read32(header.data())!=0x31424346u && read32(header.data())!=0x32424346u &&
             !(optical && read32(header.data())==0x33424346u)) ||
            size!=std::streamoff(read32(header.data()+8)))
            return;
        const auto count=read32(header.data()+4);
        if(!count || count>4096) return;
        Bytes directory(24*count);
        if(!in.read(reinterpret_cast<char*>(directory.data()),std::streamsize(directory.size())) ||
           crc32(directory)!=read32(header.data()+12))return;
        decltype(index) pages;
        uint64_t offset=header.size()+directory.size();
        for(size_t i=0;i<directory.size();i+=24){
            const auto* row=directory.data()+i;
            TileKey key{int(read32(row)),int(read32(row+4)),int(read32(row+8))};
            Record record{read32(row+12), read32(row+16), read32(row+20)};
            if(!valid(key) || key.z<10 || record.offset!=offset || !record.bytes ||
               record.bytes>8*pixels || !pages.emplace(key,record).second)
                return;
            offset+=record.bytes;
        }
        if(size!=std::streamoff(offset))return;
        file=source;
        index=std::move(pages);
        fineDepth=header[3]=='3';
        hasColour=fineDepth || header[3]=='2';
    }

    void apply(TilePixels& tile, bool estimated = false) const {
        auto entry=index.find(tile.key);
        if(entry==index.end() || tile.heights.size()!=pixels || tile.rgba.size()!=4*pixels)
            return;
        auto [offset,length,crc]=entry->second;
        std::ifstream in(file,std::ios::binary);
        Bytes page(length), planes((hasColour?7:3)*pixels);
        if(!in.seekg(offset) || !in.read(reinterpret_cast<char*>(page.data()),length) ||
           crc32(page)!=crc ||
           stbi_zlib_decode_buffer(reinterpret_cast<char*>(planes.data()),int(planes.size()),
                                   reinterpret_cast<const char*>(page.data()),int(length))!=int(planes.size()))
            return;

        // Alpha is normally free. On a void in the original mosaic,
        // keep confidence until the survey covers every suspect sample.
        if(tile.masked) {
            bool gap=false;
            for(size_t i=0;i<pixels;i++) {
                auto& confidence=tile.rgba[4*i+3];
                confidence=std::max(confidence,planes[2*pixels+i]);
                gap |= confidence<255;
            }
            tile.masked=gap;
        }
        tile.coastalSurvey = !estimated;
        tile.opticalDepth = estimated;
        tile.bathymetry = !tile.masked;
        constexpr int units=TilePixels::unitsPerMetre;
        constexpr int zero=TilePixels::seaLevel;
        static_assert(units==6 && zero+int(maxRelief)*units<=65535);
        uint16_t sum=0;
        for(size_t i=0;i<pixels;i++) {
            if((i&255)==0)sum=0;
            sum=uint16_t(sum+planes[i]+256*planes[pixels+i]);
            int signedLevel=int(sum)-zero;
            // Optical depths have finer codes near the waterline. Older
            // banks use the survey scale throughout. Convert just once.
            if (estimated && !fineDepth && signedLevel<0) {
                const int depth=-signedLevel;
                const int code=depth<=48 ? depth*128 : 1024*units+(depth-48)*16;
                signedLevel=-std::min(zero,(code+units/2)/units);
            }
            unsigned above=unsigned(std::clamp(signedLevel,0,int(maxRelief)*units));
            unsigned weight=planes[2*pixels+i];
            auto& surface=tile.heights[i];
            surface=uint16_t(((255-weight)*surface+weight*above+127)/255);
            if(hasColour){
                // The per-pixel confidence excludes cloud-contaminated
                // observations. Feather the whole mosaic into its parent.
                unsigned alpha=(weight*planes[6*pixels+i]+127)/255;
                for(size_t channel=0;channel<3;channel++){
                    auto& colour=tile.rgba[4*i+channel];
                    colour=uint8_t(((255-alpha)*colour+alpha*planes[(3+channel)*pixels+i]+127)/255);
                }
            }
            if(tile.bathymetry) {
                // Preserve depth and optical coverage independently. A
                // fading chart never creates a trench in a dry headland.
                surface=uint16_t(zero+(surface==0 && weight!=0 ? std::min(0,signedLevel) : int(surface)));
                tile.rgba[4*i+3]=uint8_t(weight);
            }
        }
    }
};

bool inflateGzip(Span source,Bytes& inflated) {
    if (source.size() >= 2 && source[0] == 31 && source[1] == 139) {
        if (source.size() < 20 || source[2] != 8 || (source[3] & 0xe0))
            return false;
        size_t end = source.size() - 8;
        size_t first = 10;
        if (source[3] & 4)
            first += 2 + source[10] + (size_t(source[11]) << 8);
        for (uint8_t flag : {8, 16}) {
            if (!(source[3] & flag))
                continue;
            while (first < end && source[first] != 0)
                ++first;
            ++first;
        }
        if (source[3] & 2)
            first += 2;
        uint32_t n = read32(source.data() + end + 4);
        if (first >= end || n == 0 || n > (16u << 20))
            return false;
        inflated.resize(n);
        if (stbi_zlib_decode_noheader_buffer(reinterpret_cast<char*>(inflated.data()), int(n),
                                             reinterpret_cast<const char*>(source.data() + first),
                                             int(end - first)) != int(n) ||
            crc32(inflated) != read32(source.data() + end))
            return false;
        return true;
    }
    return false;
}
bool decode(Span source, Span extra, VectorTile& tile, Surveys survey) {
    if (source.empty() || !extra.empty())
        return false;
    Bytes inflated;
    if (source.size()>=2 && source[0]==31 && source[1]==139) {
        if(!inflateGzip(source,inflated)) return false;
        source=inflated;
    }
    try {
        if (lightLevel(tile.key.z)) {
            tile.ground = decodeNightMap(tile.key, source, &tile.lightSources);
        } else if(tile.key.z==int(skylineZoom)){
            auto page=decodeDistant(tile.key,source);
            if(page.blocks.size()>distantLimit)return false;
            tile.origin=page.origin;
            tile.span=page.span;
            tile.buildings.reserve(page.blocks.size());
            for(const auto& block:page.blocks) {
                auto a=block.shape,b=block.size;
                auto parcel=architecture::blockSite(page.origin,page.key.x,page.key.y,a,page.span);
                auto material=parcel.appearance(b);
                float bound=std::hypot(b.x,b.y,b.z*.5f+3.);
                tile.buildings.push_back({{a.x,b.z,a.y,bound},{a.z,a.w,b.x,b.y},
                                           0,0,0,0,parcel.seed,material.paint,-5.f,0.f,{0,0,0,float(material.code)}});
            }
            ManhattanSurvey::skyline(tile, survey.city);
            replaceLandmarks(tile);
        }else{
            tile=decodeVectorTile(tile.key,source,survey.city,survey.canopy);
            replaceLandmarks(tile);
            prepareLakes(tile);
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

enum class Lookup { Missing, Corrupt, Hit };

// FVN1 has a small always-resident directory. Each independent zlib
// member covers two degrees plus a gutter. A corrupt or missing member
// falls back to the low-resolution globe and never enters the HTTP queue.
class RadianceAtlas {
    fs::path file;
    Bytes directory;
    static constexpr size_t entry = 12;
    static constexpr size_t indexBytes = entry * radianceWidth * radianceHeight;
    static constexpr size_t side = vectorGroundSide;
    static constexpr size_t maxPacked = 270000;

  public:
    void open(const fs::path& path) {
        std::ifstream f(path, std::ios::binary | std::ios::ate);
        if (!f)
            return;
        auto bytes = f.tellg();
        std::array<uint8_t,24> header{};
        Bytes index(indexBytes);
        if (!f.seekg(0) || !f.read(reinterpret_cast<char*>(header.data()), header.size()) ||
            read32(header.data()) != 0x314e5646 || read32(header.data()+4) != radianceWidth ||
            read32(header.data()+8) != radianceHeight || read32(header.data()+12) != side ||
            read32(header.data()+16) != 16 ||
            !f.read(reinterpret_cast<char*>(index.data()), std::streamsize(index.size())) ||
            crc32(index) != read32(header.data()+20))
            return;
        uint64_t begin = header.size()+indexBytes;
        for (size_t i=0; i<indexBytes; i+=entry) {
            if (read32(index.data()+i) != begin || read32(index.data()+i+4)>maxPacked)
                return;
            begin += read32(index.data()+i+4);
        }
        if (bytes != std::streamoff(begin))
            return;
        directory = std::move(index);
        file = path;
    }

    bool available() const { return !directory.empty(); }

    bool contains(TileKey key) const {
        return available() && key.z == radianceKey && key.x >= 0 && key.x < radianceWidth &&
               key.y >= 0 && key.y < radianceHeight;
    }

    Lookup load(VectorTile& tile) const {
        if (!contains(tile.key))
            return Lookup::Missing;
        const auto* row = directory.data() + entry * (tile.key.y * radianceWidth + tile.key.x);
        const uint32_t len = read32(row+4);
        tile.ground.resize(lightBytes);
        if (!len)
            return Lookup::Hit;
        Bytes payload(len), data(side*side);
        std::ifstream f(file, std::ios::binary);
        if (!f.seekg(read32(row)) || !f.read(reinterpret_cast<char*>(payload.data()), len) ||
            crc32(payload) != read32(row+8) ||
            stbi_zlib_decode_buffer(reinterpret_cast<char*>(data.data()),int(data.size()),
                                    reinterpret_cast<const char*>(payload.data()),int(len)) != int(data.size()))
            return Lookup::Corrupt;
        // Preserve the first and second log-radiance moments. The mips
        // can then distinguish a bright core from a uniform neighbourhood.
        for (size_t i=0; i<data.size(); ++i) {
            unsigned v = data[i];
            tile.ground[2*i] = uint8_t(v);
            tile.ground[2*i+1] = uint8_t((v*v+127)/255);
        }
        return Lookup::Hit;
    }
};

class Cache {
    struct Entry {
        uint64_t bytes;
        fs::file_time_type touched;
    };
    fs::path root;
    bool vectors{};
    uint32_t magic(TileKey key) const {
        if (key.layer == TileLayer::Aerial)
            return 0x31304146u; // FA01
        if (key.layer == TileLayer::Elevation)
            return 0x31304546u; // FE01
        return vectors ? 0x31305646u : 0x31304746u;
    }
    const char* suffix(TileLayer layer) const {
        if (layer == TileLayer::Aerial)
            return ".aerial";
        if (layer == TileLayer::Elevation)
            return ".dem";
        return vectors ? ".city" : ".frog";
    }
    uint64_t limit, used{};
    std::mutex indexMutex; // Never acquired on the render thread.
    std::unordered_map<TileKey, Entry, Hash> entries;

    fs::path path(TileKey k) const {
        return root / std::to_string(k.z) / std::to_string(k.x) / (std::to_string(k.y) + suffix(k.layer));
    }

    // Trim a batch rather than sorting the index on each new tile.
    void trim(uint64_t incoming) {
        if (used <= limit - incoming)
            return;
        std::vector<TileKey> order;
        order.reserve(entries.size());
        for (const auto& [key, entry] : entries)
            order.push_back(key);
        std::sort(order.begin(), order.end(),
                  [&](TileKey a, TileKey b) { return entries.at(a).touched < entries.at(b).touched; });
        const uint64_t target = std::min(limit - incoming, entries.size() < 10 ? limit : limit - limit / 10);
        for (auto key : order) {
            if (used <= target)
                break;
            std::error_code ec;
            fs::remove(path(key), ec);
            if (!ec) {
                used -= entries.at(key).bytes;
                entries.erase(key);
            }
        }
    }

  public:
    Cache(fs::path root, uint64_t limit, bool vectors)
        : root(std::move(root)), vectors(vectors), limit(limit) {}

    // One worker inventories owned files while the other can immediately serve a cache hit.
    // Ignore unrelated files and never follow directory symlinks.
    void scan(const std::atomic_bool& stopping) {
        if (root.empty() || !limit)
            return;
        std::scoped_lock lock(indexMutex);
        used = 0;
        entries.clear();
        auto number = [](const fs::path& p) {
            const auto name = p.string();
            int value = -1;
            auto [end, ec] = std::from_chars(name.data(), name.data() + name.size(), value);
            return ec == std::errc{} && end == name.data() + name.size() ? value : -1;
        };
        std::error_code ec;
        for (fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, ec),
             end;
             !ec && it != end && !stopping; it.increment(ec)) {
            const fs::path& p = it->path();
            if (it.depth() < 2) {
                int n = number(p.filename());
                if (it.depth() == 0 ? n < 6 || n > aerialMax : n < 0 || n >= (1 << aerialMax))
                    it.disable_recursion_pending();
                continue;
            }
            it.disable_recursion_pending();
            TileLayer layer = TileLayer::Base;
            if (!vectors && p.extension() == ".aerial")
                layer = TileLayer::Aerial;
            if (!vectors && p.extension() == ".dem")
                layer = TileLayer::Elevation;
            if (p.extension() != suffix(layer))
                continue;
            TileKey key{number(p.parent_path().parent_path().filename()), number(p.parent_path().filename()),
                        number(p.stem()), layer};
            std::error_code fileError;
            if (!valid(key) || path(key) != p || !fs::is_regular_file(it->symlink_status(fileError)))
                continue;
            auto size = it->file_size(fileError);
            if (fileError)
                continue;
            auto time = it->last_write_time(fileError);
            if (!fileError) {
                entries[key] = {size, time};
                used += size;
            }
        }
        if (!stopping)
            trim(0);
    }

    template <typename Payload> Lookup load(Payload& out, Surveys survey) {
        if (root.empty())
            return Lookup::Missing;
        auto file = path(out.key);
        std::ifstream in(file, std::ios::binary | std::ios::ate);
        if (!in)
            return Lookup::Missing;
        const auto size = std::streamoff(in.tellg());
        if (size <= std::streamoff(headerSize) ||
            size > std::streamoff(headerSize + (vectors ? maxVectorBody : 2 * maxBody)))
            return Lookup::Corrupt;
        Bytes bytes(static_cast<size_t>(size));
        if (!in.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size))
            return Lookup::Corrupt;
        const auto* p = bytes.data();
        Span payload = Span(bytes).subspan(headerSize);
        const uint32_t jpg = read32(p + 16), png = read32(p + 20);
        if (read32(p) != magic(out.key) || read32(p + 4) != uint32_t(out.key.z) ||
            read32(p + 8) != uint32_t(out.key.x) || read32(p + 12) != uint32_t(out.key.y) ||
            jpg > (vectors ? maxVectorBody : maxBody) ||
            png > (vectors                                 ? 0
                   : out.key.layer == TileLayer::Elevation ? maxReliefBody
                                                           : maxBody) ||
            jpg + png != payload.size() || read32(p + 24) != checksum(payload) ||
            !decode(payload.first(jpg), payload.subspan(jpg), out, survey))
            return Lookup::Corrupt;
        if (limit) {
            std::unique_lock lock(indexMutex, std::try_to_lock);
            if (lock.owns_lock()) {
                const auto now = fs::file_time_type::clock::now();
                auto found = entries.find(out.key);
                if (found != entries.end() && now - found->second.touched > 1min) {
                    found->second.touched = now;
                    std::error_code ec;
                    fs::last_write_time(file, now, ec);
                }
            }
        }
        return Lookup::Hit;
    }

    void store(TileKey key, Span jpg, Span png) {
        const size_t size = headerSize + jpg.size() + png.size();
        if (root.empty() || limit < size)
            return;
        Bytes data(size);
        auto* p = data.data();
        write32(p, magic(key));
        write32(p + 4, key.z);
        write32(p + 8, key.x);
        write32(p + 12, key.y);
        write32(p + 16, uint32_t(jpg.size()));
        write32(p + 20, uint32_t(png.size()));
        std::copy(jpg.begin(), jpg.end(), p + headerSize);
        std::copy(png.begin(), png.end(), p + headerSize + jpg.size());
        write32(p + 24, checksum(Span(data).subspan(headerSize)));

        auto final = path(key);
        auto temp = final;
        temp += ".part." + std::to_string(Clock::now().time_since_epoch().count());
        std::error_code ec;
        fs::create_directories(final.parent_path(), ec);
        if (ec)
            return;
        std::scoped_lock lock(indexMutex);
        trim(size);
        if (used > limit - size)
            return;
        std::ofstream out(temp, std::ios::binary);
        out.write(reinterpret_cast<const char*>(p), std::streamsize(data.size()));
        out.close();
        if (out)
            fs::rename(temp, final, ec);
        if (!out || ec) {
            fs::remove(temp, ec);
            return;
        }
        if (auto found = entries.find(key); found != entries.end())
            used -= found->second.bytes;
        used += size;
        entries[key] = {size, fs::file_time_type::clock::now()};
    }
};

// One client per worker, retaining the TLS sessions for all sources. Each response
// has a strict size limit. A server asking for less traffic slows down all requests.
constexpr const char* hosts[] = {"tiles.maps.eox.at",     "elevation-tiles-prod.s3.amazonaws.com",
                                 "tiles.openfreemap.org", "aviationweather.gov",
                                 "wmts.geo.admin.ch",     "imagery.nationalmap.gov",
                                 "tiles.mapterhorn.com",  "tiles.arcgis.com"};
size_t responseLimit(int source) {
    if (source == 6)
        return maxReliefBody;
    return source == 2 || source == 3 ? maxVectorBody : maxBody;
}

#ifdef _WIN32
struct HttpCloser {
    void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
};
using HttpHandle = std::unique_ptr<void, HttpCloser>;

class Client {
    HttpHandle session;
    HttpHandle connections[std::size(hosts)];

  public:
    Client()
        : session(WinHttpOpen(L"FrogEngine/0.5 (https://github.com/goldflag/frog-engine)",
                              WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0)) {
        if (session)
            WinHttpSetTimeouts(session.get(), 2000, 3000, 3000, 4000);
    }

    std::string vectorPrefix;
    long get(int source, const std::string& path, Bytes& data, const std::atomic_bool& cancelled) {
        if (!session || cancelled)
            return 0;
        auto& connection = connections[source];
        if (!connection) {
            std::string host(hosts[source]);
            connection.reset(WinHttpConnect(session.get(), std::wstring(host.begin(), host.end()).c_str(),
                                            INTERNET_DEFAULT_HTTPS_PORT, 0));
        }
        if (!connection)
            return 0;
        auto wide = std::wstring(path.begin(), path.end());
        HttpHandle request(WinHttpOpenRequest(connection.get(), L"GET", wide.c_str(), nullptr,
                                              WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                              WINHTTP_FLAG_SECURE));
        DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        const wchar_t* extra = source == 2 && path != "/planet" ? L"Accept-Encoding: gzip\r\n" : nullptr;
        if (!request ||
            !WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
            !WinHttpSendRequest(request.get(), extra, extra ? DWORD(-1) : 0, WINHTTP_NO_REQUEST_DATA, 0, 0,
                                0) ||
            cancelled || !WinHttpReceiveResponse(request.get(), nullptr))
            return 0;
        DWORD status{}, length = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 WINHTTP_HEADER_NAME_BY_INDEX, &status, &length, WINHTTP_NO_HEADER_INDEX))
            return 0;
        if (status != 200)
            return long(status);
        std::array<uint8_t, 16384> buffer;
        const auto until = Clock::now() + 8s;
        while (!cancelled && Clock::now() < until) {
            DWORD n{};
            if (!WinHttpReadData(request.get(), buffer.data(), DWORD(buffer.size()), &n) ||
                data.size() + n > responseLimit(source))
                return 0;
            if (!n)
                return 200;
            data.insert(data.end(), buffer.begin(), buffer.begin() + n);
        }
        return 0;
    }
};
#else
class Client {
    CURLM* pool{};
    CURL* handle{};
    curl_slist* compressed{};
    struct Response {
        Bytes& data;
        size_t limit;
    };

    static size_t append(char* src, size_t size, size_t count, void* user) {
        auto& [data, limit] = *static_cast<Response*>(user);
        if (!size || count > (limit - data.size()) / size)
            return 0;
        try {
            data.insert(data.end(), src, src + size * count);
        } catch (...) {
            return 0;
        }
        return size * count;
    }

  public:
    Client() {
        static const auto init = curl_global_init(CURL_GLOBAL_DEFAULT);
        if (init != CURLE_OK)
            return;
        pool = curl_multi_init();
        handle = curl_easy_init();
        if (handle) {
            curl_easy_setopt(handle, CURLOPT_USERAGENT,
                             "FrogEngine/0.5 (https://github.com/goldflag/frog-engine)");
            curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
            curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT_MS, 3000L);
            curl_easy_setopt(handle, CURLOPT_TIMEOUT_MS, 8000L);
            curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, append);
            compressed = curl_slist_append(nullptr, "Accept-Encoding: gzip");
        }
    }

    ~Client() {
        if (handle)
            curl_easy_cleanup(handle);
        if (pool)
            curl_multi_cleanup(pool);
        curl_slist_free_all(compressed);
    }

    std::string vectorPrefix;
    long get(int source, const std::string& path, Bytes& data, const std::atomic_bool& cancelled) {
        if (!handle || !pool || cancelled)
            return 0;
        std::string url = std::string("https://") + hosts[source] + path;
        curl_easy_setopt(handle, CURLOPT_URL, url.c_str());
        Response body{data, responseLimit(source)};
        curl_easy_setopt(handle, CURLOPT_HTTPHEADER, source == 2 && path != "/planet" ? compressed : nullptr);
        curl_easy_setopt(handle, CURLOPT_MAXFILESIZE, long(body.limit));
        curl_easy_setopt(handle, CURLOPT_WRITEDATA, &body);
        if (curl_multi_add_handle(pool, handle) != CURLM_OK)
            return 0;
        // Poll even when the server stalls, so replacing the view can abort an obsolete transfer.
        int running{};
        while (!cancelled && curl_multi_perform(pool, &running) == CURLM_OK && running > 0) {
            if (curl_multi_poll(pool, nullptr, 0, 50, nullptr) != CURLM_OK)
                break;
        }
        long status{};
        int remaining{};
        while (auto* msg = curl_multi_info_read(pool, &remaining)) {
            if (msg->msg == CURLMSG_DONE && msg->data.result == CURLE_OK)
                curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
        }
        curl_multi_remove_handle(pool, handle);
        return status;
    }
};
#endif

struct Transfer {
    Lookup lookup{Lookup::Missing};
    uint64_t received{};
    long status{};
    bool downloaded{};
};

template <class Payload>
Transfer fetch(Payload& tile, Client* client, Cache& cache, Cache& seed, const std::atomic_bool& cancelled,
               Surveys survey) {
    Transfer result;
    if (!client) {
        result.lookup = cache.load(tile, survey);
        if (result.lookup != Lookup::Hit && !cancelled) {
            auto fallback = seed.load(tile, survey);
            if (fallback != Lookup::Missing)
                result.lookup = fallback;
        }
        return result;
    }
    auto z = std::to_string(tile.key.z), x = std::to_string(tile.key.x), y = std::to_string(tile.key.y);
    Bytes jpg, png;
    if constexpr (std::is_same_v<Payload, VectorTile>) {
        auto& prefix = client->vectorPrefix;
        if (prefix.empty()) {
            Bytes metadata;
            result.status = client->get(2, "/planet", metadata, cancelled);
            if (result.status != 200 || cancelled || metadata.empty())
                return result;
            const std::string_view doc(reinterpret_cast<const char*>(metadata.data()), metadata.size());
            constexpr std::string_view host = "https://tiles.openfreemap.org";
            constexpr std::string_view source = "https://tiles.openfreemap.org/planet/";
            auto start = doc.find(source);
            if (start == doc.npos)
                return result;
            auto end = doc.find("/{z}/{x}/{y}.pbf", start + source.size());
            if (end == doc.npos || end - start > 128)
                return result;
            auto version = doc.substr(start + source.size(), end - start - source.size());
            if (version.empty() ||
                version.find_first_not_of(
                    "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_-") != doc.npos)
                return result;
            prefix = std::string(doc.substr(start + host.size(), end - start - host.size())) + "/";
        }
        result.status = client->get(2, prefix + z + "/" + x + "/" + y + ".pbf", jpg, cancelled);
        if (result.status == 404)
            prefix.clear();
    } else if (tile.key.layer == TileLayer::Elevation) {
        result.status = client->get(6, "/" + z + "/" + x + "/" + y + ".webp", png, cancelled);
    } else if (tile.key.layer == TileLayer::Aerial) {
        auto source = surveySource(tile.key);
        int host = source == SurveySource::Swiss ? 4 : source == SurveySource::NewYork ? 7 : 5;
        result.status = client->get(host, aerialPath(tile.key, source), jpg, cancelled);
    } else {
        const std::string photo = "/wmts/1.0.0/s2cloudless_3857/default/g/" + z + "/" + y + "/" + x + ".jpg";
        const std::string dem = "/terrarium/" + z + "/" + x + "/" + y + ".png";
        result.status = client->get(0, photo, jpg, cancelled);
        if (result.status == 200 && !cancelled)
            result.status = client->get(1, dem, png, cancelled);
    }
    result.received = jpg.size() + png.size();
    if (result.status == 200 && !cancelled && decode(jpg, png, tile, survey)) {
        result.downloaded = true;
        cache.store(tile.key, jpg, png);
    }
    return result;
}
} // namespace

std::vector<uint8_t> weather_io::download(const std::atomic_bool& cancelled) {
    Client client;
    Bytes bytes;
    auto status=client.get(3,"/data/cache/metars.cache.csv.gz",bytes,cancelled);
    if (status!=200 || cancelled) return {};
    return bytes;
}
bool weather_io::decompress(std::span<const uint8_t> bytes, std::vector<uint8_t>& out) {
    return inflateGzip(bytes,out);
}

template <class Payload> struct TileReader<Payload>::Impl {
    static constexpr bool vectors = std::is_same_v<Payload, VectorTile>;
    static constexpr size_t maxReady = vectors ? 4 : 32;
    struct Worker {
        std::thread thread;
        std::atomic_bool cancel{};
        std::optional<TileKey> current;
    };
    struct Retry {
        Clock::time_point until;
        int tries{};
    };
    const bool online;
    Cache cache, seed;
    UrbanGround grade;
    CoastalRelief coast, banks;
    ParkSurvey park;
    ManhattanSurvey manhattan;
    CanopySurvey canopy;
    RadianceAtlas radiance;
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic_bool stopping{};
    std::array<Worker, 2> workers;
    std::vector<TileKey> pending;
    std::unordered_set<TileKey, Hash> network; // Subset of pending that missed both local sources.
    std::vector<Payload> ready;
    std::unordered_map<TileKey, Retry, Hash> retries;
    Clock::time_point pauseUntil{};
    int networkErrors{};
    TileIoStats counts;

    Impl(fs::path dir, bool online, uint64_t limit, fs::path packaged)
        : online(online), cache(std::move(dir), online ? limit : 0, vectors),
          seed(packaged, 0, vectors) {
        if constexpr (!vectors)
            grade.load(packaged);
        if (!packaged.empty()) {
            if constexpr (!vectors) {
                coast.open(packaged.parent_path() / "coastal-relief.bin");
                banks.open(packaged.parent_path() / "shallow-banks.bin", true);
            }
            park.load(packaged.parent_path() / "central-park.bin", vectors);
            if constexpr (vectors) {
                manhattan.load(packaged.parent_path() / "manhattan-survey.bin");
                canopy.open(packaged.parent_path() / "canopy-height.bin");
                radiance.open(packaged.parent_path() / "night-radiance.bin");
            }
        }
        ready.reserve(maxReady);
        try {
            for (auto& worker : workers)
                worker.thread = std::thread([this, &worker] { run(worker); });
        } catch (...) {
            shutdown();
            throw;
        }
    }

    ~Impl() { shutdown(); }

    void shutdown() {
        {
            std::scoped_lock lock(mutex);
            stopping = true;
            for (auto& worker : workers)
                worker.cancel = true;
        }
        wake.notify_all();
        for (auto& worker : workers)
            if (worker.thread.joinable())
                worker.thread.join();
    }

    void run(Worker& worker) {
        std::optional<Client> client;
        if (online) {
            client.emplace();
            if (&worker == workers.data()) {
                try {
                    cache.scan(stopping);
                } catch (const fs::filesystem_error&) {
                    // An inaccessible directory must not prevent online rendering.
                }
            }
        }
        std::unique_lock lock(mutex);
        for (;;) {
            wake.wait(lock, [&] {
                return stopping || (!pending.empty() && ready.size() + counts.active < maxReady);
            });
            if (stopping)
                return;
            // Give every visible tile a chance to hit disk before starting a new HTTP request.
            auto next =
                std::find_if(pending.begin(), pending.end(), [&](auto k) { return !network.contains(k); });
            const bool remote = next == pending.end();
            if (remote)
                next = pending.begin();
            const auto key = *next;
            pending.erase(next);
            if (remote)
                network.erase(key);
            worker.current = key;
            worker.cancel = false;
            ++counts.active;
            const bool local = vectors && key.z==radianceKey;
            const bool canDownload = !local && remote && Clock::now() >= pauseUntil;
            lock.unlock();

            Payload tile{};
            tile.key = key;
            Transfer result;
            try {
                if constexpr (vectors) {
                    if (local)
                        result.lookup = radiance.load(tile);
                }
                if (!local && (!remote || canDownload))
                    result = fetch(tile, canDownload ? &*client : nullptr, cache, seed, worker.cancel,
                                   {manhattan.page(key), canopy.page(key)});
                if constexpr (!vectors) {
                    if (key.layer == TileLayer::Base) {
                        grade.apply(tile);
                        coast.apply(tile);
                        if (!tile.coastalSurvey)
                            banks.apply(tile, true);
                    }
                }
                if (!local && key.layer == TileLayer::Base &&
                    (result.lookup == Lookup::Hit || result.downloaded))
                    park.apply(tile);
            } catch (const std::exception&) {
                // Handle local I/O failures as a missing tile. Its parent stays visible.
            }

            lock.lock();
            worker.current.reset();
            --counts.active;
            counts.bytes += result.received;
            if (worker.cancel)
                continue;
            if (canDownload) {
                if (result.status == 429 || result.status == 503)
                    pauseUntil = Clock::now() + 30s;
                if (result.status == 0 || result.status >= 500) {
                    // Offline connections can fail immediately. Back off across tile keys too.
                    networkErrors = std::min(6, networkErrors + 1);
                    if (networkErrors >= 3)
                        pauseUntil = std::max(pauseUntil, Clock::now() + 1s * (1 << (networkErrors - 2)));
                } else {
                    networkErrors = 0;
                }
            }
            if (result.lookup == Lookup::Corrupt ||
                (canDownload && result.lookup == Lookup::Missing && !result.downloaded))
                ++counts.failures;
            if (!local && !remote && online && result.lookup != Lookup::Hit) {
                network.insert(key);
                pending.push_back(key);
                wake.notify_one();
            } else if (result.lookup == Lookup::Hit || result.downloaded) {
                if (result.downloaded)
                    ++counts.downloads;
                else
                    ++counts.hits;
                retries.erase(key);
                ready.push_back(std::move(tile));
            } else {
                if (retries.size() >= maxJobs * 4)
                    retries.erase(retries.begin());
                auto& retry = retries[key];
                if (canDownload)
                    retry.tries = std::min(6, retry.tries + 1);
                auto delay = online ? 1s * (1 << retry.tries) : 30s;
                if (key.layer != TileLayer::Base && (result.status == 404 || result.status == 200))
                    delay = 10min;
                retry.until = std::max(pauseUntil, Clock::now() + delay);
            }
        }
    }
};

template <class Payload>
TileReader<Payload>::TileReader(fs::path cache, bool online, uint64_t diskBudget, fs::path seed)
    : impl(std::make_unique<Impl>(std::move(cache), online, diskBudget, std::move(seed))) {
}
template <class Payload> TileReader<Payload>::~TileReader() = default;

template <class Payload> void TileReader<Payload>::request(std::span<const TileKey> missing) {
    std::unordered_set<TileKey, Hash> wanted;
    std::vector<TileKey> jobs;
    wanted.reserve(std::min(maxJobs, missing.size()));
    jobs.reserve(std::min(maxJobs, missing.size()));
    for (auto key : missing) {
        bool pyramid =
            valid(key) &&
            (!Impl::vectors || (key.layer == TileLayer::Base &&
                                (key.z == int(cityZoom) || key.z == int(skylineZoom) || lightLevel(key.z))));
        if ((pyramid || (Impl::vectors && impl->radiance.contains(key))) && wanted.insert(key).second)
            jobs.push_back(key);
        if (jobs.size() == maxJobs)
            break;
    }

    auto& s = *impl;
    bool start;
    {
        std::scoped_lock lock(s.mutex);
        for (auto& worker : s.workers)
            if (worker.current && !worker.cancel && !wanted.erase(*worker.current))
                worker.cancel = true;
        // A camera move can promote a tile that was already decoded. Reorder the small
        // (at most 32 item) upload queue and discard results that have left the view.
        auto first = s.ready.begin();
        for (auto key : jobs) {
            if (first == s.ready.end())
                break;
            auto item =
                std::find_if(first, s.ready.end(), [&](const Payload& tile) { return tile.key == key; });
            if (item != s.ready.end()) {
                std::iter_swap(first, item);
                ++first;
                wanted.erase(key);
            }
        }
        s.ready.erase(first, s.ready.end());
        std::erase_if(s.network, [&](TileKey key) { return !wanted.contains(key); });
        const auto now = Clock::now();
        std::erase_if(jobs, [&](TileKey key) {
            auto retry = s.retries.find(key);
            return !wanted.contains(key) || (retry != s.retries.end() && now < retry->second.until);
        });
        s.pending.swap(jobs);
        start = !s.pending.empty() && s.ready.size() + s.counts.active < Impl::maxReady;
    }
    if (start)
        s.wake.notify_all();
}

template <class Payload> std::optional<Payload> TileReader<Payload>::pop() {
    auto& s = *impl;
    std::unique_lock lock(s.mutex);
    if (s.ready.empty())
        return {};
    auto tile = std::move(s.ready.front());
    s.ready.erase(s.ready.begin());
    lock.unlock();
    s.wake.notify_one();
    return tile;
}

template <class Payload> TileIoStats TileReader<Payload>::stats() const {
    auto& s = *impl;
    std::scoped_lock lock(s.mutex);
    auto result = s.counts;
    result.queued = int(s.pending.size());
    result.ready = int(s.ready.size());
    return result;
}
template <class Payload> bool TileReader<Payload>::hasRadiance() const {
    return impl->radiance.available();
}
template class TileReader<TilePixels>;
template class TileReader<VectorTile>;
} // namespace frog
