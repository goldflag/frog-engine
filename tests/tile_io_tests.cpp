#include "tile_fixture.hpp"

namespace {
using namespace test_tiles;
constexpr TileKey alps{10, 534, 362};

void checkSpikes() {
    TilePixels page{{12, 3626, 1615}, {}, std::vector<uint16_t>(256 * 256, 834)};
    constexpr int spike = 94 * 256 + 212;
    page.heights[spike - 1] = 0;
    page.heights[spike] = 2176;
    page.heights[spike + 256] = 1417;
    page.heights[spike + 512 + 1] = 1671;
    page.heights[spike + 768 + 1] = 165;
    page.heights[spike - 3] = 887;
    page.heights[spike + 20] = 2200;
    for (int x = 0; x < 256; ++x)
        page.heights[256 * 140 + x] = 2990;
    for (auto& h : page.heights)
        h *= TilePixels::unitsPerMetre;
    auto original = page.heights;
    page.key.z = 10;
    page.repairElevationSpikes();
    require(page.heights == original, "retain coarse elevation changes");
    page.key.z = 12;
    page.repairElevationSpikes();
    for (int i : {spike - 1, spike, spike + 256, spike + 512 + 1, spike + 768 + 1})
        original[i] = 834 * TilePixels::unitsPerMetre;
    require(page.heights == original, "repair paired overshoot only, preserving ridge and isolated peak");
}

void checkSignedSpikes() {
    // Low island intersected by adjacent positive and negative excursions.
    // The first pair touches the page boundary, the second sits inland.
    constexpr int count = 256*256;
    constexpr int unit = TilePixels::unitsPerMetre;
    TilePixels tile{{11,1872,1142}, {}, std::vector<uint16_t>(count,11 * unit)};
    Bytes bytes(3*count);
    auto sample = [&](int i,int level) {
        bytes[3*i] = uint8_t((level+32768) >> 8);
        bytes[3*i+1] = uint8_t(level+32768);
        tile.heights[i] = uint16_t(std::max(0,level)*unit);
    };
    for(int i = 0;i < count;i++) sample(i,11);
    for(int k : {31, 256*202+31}) {
        sample(k,1877);
        sample(k+256,1316);
        sample(k+769,-422);
    }
    sample(49,1020);
    for(int j = 56; j < 163; ++j)
        for(int i = 40; i < 130; ++i)
            sample(256*j+i, i < 90 ? 449 : -865);
    tile.repairElevationSpikes(bytes);
    require(tile.heights[31]==11*unit && tile.heights[256*202+31]==11*unit &&
            tile.heights[256*203+31]==11*unit, "paired undershoot survives sea-level clamp");
    require(tile.heights[49]==1020*unit && tile.heights[256*69+89]==449*unit &&
            !tile.heights[256*69+90], "preserve isolated summit and sustained coastal relief");
}

void checkCoastalFill() {
    constexpr int count=256*256;
    TilePixels tile{{15,1857,14309}, Bytes(count*4,255), std::vector<uint16_t>(count)};
    Bytes raw(count*3);
    auto set=[&](int i,int metres,int fraction=0){
        raw[3*i]=uint8_t((32768+metres)>>8);
        raw[3*i+1]=uint8_t(32768+metres);
        raw[3*i+2]=uint8_t(fraction);
    };
    for(int i=0;i<count;i++)set(i,107,i%256<93 ? 0 : 48);
    tile.maskCoastalFill(raw);
    require(!tile.masked,"a real shelf or a flat lake is not a terrain void");
    for(int j=0;j<170;j++)set(j*256+162,-218);
    tile.maskCoastalFill(raw);
    require(!tile.masked,"negative samples far from a flat region are insufficient");
    for(int j=0;j<256;j++){
        set(j*256+93,-118);
        set(j*256+94,-200);
        if(j>=110 && j<=155)
            for (int x=181;x<200;x++)set(j*256+x,107);
    }
    tile.maskCoastalFill(raw);
    require(tile.masked && tile.confidence(.17,.5)==0 && tile.confidence(.73,.5)==1,
            "use parent over the fill alone, retaining the detached plateau");
    require(tile.confidence(94./256.,.5)==0 && tile.confidence(99.5/256.,.5)==1,
            "stop the first two invalid shoreline taps");
    double middle=tile.confidence(97./256.,.5);
    require(middle>.45 && middle<.55,"confidence should be bilinear at half texels");
    require(tile.rgba[0]==255 && tile.rgba[3]==0 && tile.rgba.back()==255,
            "preserve the image channels");
    auto low=tile;
    low.key.z=12;
    low.masked=false;
    low.maskCoastalFill(raw);
    require(!low.masked,"retain low-resolution samples");
}

void checkGrade() {
    Scratch root;
    auto seed = root.path / "starter";
    auto cache = root.path / "cache";
    TileKey page{13, 4224, 2963};
    write(path(cache,page),fixture(page));
    auto sample = [&] {
        TileIO io(cache,false,0,seed);
        io.request(std::span(&page,1));
        waitFor([&] { return io.stats().ready == 1; }, "graded terrain page");
        return io.pop()->heights;
    };
    auto source=sample();
    Bytes pack(20+2*1024*1024);
    std::copy_n("FGD1",4,pack.begin());
    auto word=[&](unsigned index,uint32_t value) {
        for (unsigned k=0;k<4;++k) pack[4*index+k]=uint8_t(value>>(8*k));
    };
    word(1,1);
    word(3,unsigned(page.x)*256-256);
    word(4,unsigned(page.y)*256-256);
    uint32_t fnv=2166136261u;
    for(size_t j=12;j<pack.size();++j) {
        if(j>=20) {
            int height=uint32_t((j-20)/2)%1024+162;
            pack[j]=uint8_t(height >> (8*(j&1u)));
        }
        fnv=(fnv^pack[j])*16777619u;
    }
    word(2,fnv);
    write(seed/"grade.bin",pack);
    auto corrected=sample();
    require(corrected[0]==418 && corrected.back()==673 && corrected[39936]==418, "continuous grade registration");
    pack.back()^=1;
    write(seed/"grade.bin",pack);
    require(sample()==source,"bad supplemental surface leaves cached heights intact");
}

void checkCoastalRelief() {
    Scratch root;
    auto seed=root.path / "starter";
    auto file=root.path / "coastal-relief.bin";
    auto base=path(seed,alps);
    write(base,fixture(alps));
    auto read=[&] {
        TileIO io({},false,0,seed);
        io.request(std::span(&alps,1));
        waitFor([&]{return io.stats().ready==1;},"merge coastal survey");
        return *io.pop();
    };
    auto original=read();
    // Single FCB1 page. Its first five samples have elevations 3, -36,
    // -36, 0 and 8 1/3 m, and coverage 255, 255, 128, 0 and 255.
    Bytes data{'F','C','B','1',1,0,0,0,14,1,0,0,253,153,215,174,10,0,0,0,22,2,0,0,106,1,0,0,
               40,0,0,0,230,0,0,0,4,15,9,84,120,218,237,208,33,1,0,32,0,3,176,75,52,130,
               32,36,36,38,109,78,16,182,8,155,43,119,7};
    data.resize(129,0);
    data.insert(data.end(),{128,223,141,58});
    data.resize(196,0);
    data.insert(data.end(),{32,105,79,170,1});
    data.resize(263,0);
    data.insert(data.end(),{224,123,15,126,188,5,183});
    write(file,data);
    auto coast=read();
    require(coast.bathymetry && !coast.masked && coast.surfaceMetres(coast.heights[0])==3. &&
            coast.surfaceMetres(coast.heights[1])==0. && coast.heights[1]==TilePixels::seaLevel-216 &&
            coast.heights[4]==TilePixels::seaLevel+50,"signed survey height and waterline");
    require(coast.rgba[3]==255 && coast.rgba[15]==0 && coast.rgba[7]==255 && coast.rgba[11]==128 &&
            coast.heights[2]==TilePixels::seaLevel+(127*original.heights[2]+127)/255 &&
            coast.heights[3]==TilePixels::seaLevel+original.heights[3],
            "seafloor depth and partial coverage");
    // The optical extension adds independent RGB and confidence planes.
    // Its third texel has 50% terrain confidence, the fifth 50% optical.
    data.clear();
    data.insert(data.end(),{70,67,66,50,1,0,0,0,47,2,0,0,170,120,131,21,10,0,0,0,22,2,0,0,106,1,0,0,40,0,0,0,7,2,0,0,168,74,141,52,120,218,237,208,49,1,128,48,12,0,193,142,204,12,56,192,64,149,132,181,106,42,160,218,152,113,194,24,240,145,187,225,5,252,126,180,167,223,13});
    data.resize(141,0);
    data.insert(data.end(),{128,226,182,252,243,250});
    data.resize(210,0);
    data.insert(data.end(),{80,93,230,108,105,3});
    data.resize(278,0);
    data.insert(data.end(),{64,121,61,98,44,27});
    data.resize(347,0);
    data.insert(data.end(),{202,187,34,198,178,1});
    data.resize(415,0);
    data.insert(data.end(),{160,188,51,98,44,27});
    data.resize(484,0);
    data.insert(data.end(),{202,203,150,57,109});
    data.resize(552,0);
    data.insert(data.end(),{40,239,3,133,11,16,51});
    write(file,data);
    auto colour=read();
    auto banks=root.path/"shallow-banks.bin";
    std::filesystem::rename(file,banks);
    auto sand=read();
    require(sand.opticalDepth && sand.bathymetry && !sand.coastalSurvey && sand.rgba==colour.rgba,
            "optical estimate stays distinct from a survey");
    require(sand.heights[1]==TilePixels::seaLevel-1024-28*16 &&
            sand.heights[4]==coast.heights[4],"old banks convert depth but retain terrain units");
    data[3]='3';
    write(banks,data);
    auto fine=read();
    require(fine.bathymetry && fine.opticalDepth && fine.heights[1]==TilePixels::seaLevel-216 &&
            fine.surfaceMetres(fine.heights[4])==coast.surfaceMetres(coast.heights[4]),
            "preserve fine optical depth and the shared dry surface");
    std::filesystem::rename(banks,file);
    require(read().heights==original.heights, "a shallow estimate cannot replace a survey");
    data[3]='2';
    auto partial=[&](int index,int target){
        return (127*original.rgba[index]+128*target+127)/255;
    };
    require(colour.coastalSurvey && colour.bathymetry && colour.heights==coast.heights &&
            colour.rgba[0]==50 && colour.rgba[1]==81 && colour.rgba[2]==37 &&
            colour.rgba[4]==original.rgba[4] && colour.rgba[8]==partial(8,80) &&
            colour.rgba[12]==original.rgba[12] && colour.rgba[16]==partial(16,140) &&
            colour.rgba[11]==128,"surface reflectance blends independently of seafloor depth");
    data.back()^=1;
    write(file,data);
    require(read().heights==original.heights,"bad survey chunk retains original terrain");
    data[16]^=1;
    write(file,data);
    require(!read().bathymetry,"bad survey index stays offline");
}

void checkSeed() {
    Scratch root;
    auto packaged = root.path / "starter";
    auto cache = root.path / "cache";
    auto file = path(packaged, alps);
    write(file, fixture(alps));
    auto stamp = fs::last_write_time(file);
    TileIO io(cache, false, 1, packaged);
    const TileKey keys[]{alps, alps, {0, 0, 0}, {9, -1, 0}, {13, 8192, 0}, {6, 0, 64}, {31, 0, 0}};
    io.request(keys);
    waitFor([&] { return io.stats().ready == 1; }, "read bundled tile");
    auto tile = io.pop();
    require(tile && tile->key == alps && tile->rgba.size() == 256 * 256 * 4 &&
                tile->heights.size() == 256 * 256,
            "tile shape");
    require(tile->rgba.front() == 128 && tile->rgba.back() == 255, "opaque JPEG");
    require(tile->heights.front() == 1234.5 * TilePixels::unitsPerMetre && tile->heights.back() == 0,
            "Terrarium fractional height and sea level");
    auto s = io.stats();
    require(s.hits == 1 && s.failures == 0 && !s.queued && !s.active && !s.bytes && !s.downloads,
            "deduplication and key range");
    require(!fs::exists(cache) && fs::last_write_time(file) == stamp, "read-only replay");
    const TileKey ocean[]{{10, 161, 397}};
    write(path(packaged, ocean[0]), fixture(ocean[0], true));
    io.request(ocean);
    waitFor([&] { return io.stats().ready == 1; }, "indexed photo over sea");
    auto sea = io.pop();
    require(sea && sea->rgba.front() == 132 && sea->rgba.back() == 255, "indexed photo expansion");
}

void checkInvalid() {
    Scratch cache;
    const TileKey keys[]{alps, {10, 535, 362}, {10, 536, 362}, {10, 537, 362}};
    auto damaged = fixture(alps);
    damaged.back() ^= 1;
    write(path(cache.path, keys[0]), damaged);
    write(path(cache.path, keys[1]), fixture(alps));
    write(path(cache.path, keys[2]), {1, 2, 3});
    TileIO io(cache.path, false);
    io.request(keys);
    waitFor(
        [&] {
            auto s = io.stats();
            return !s.queued && !s.active;
        },
        "offline validation");
    auto s = io.stats();
    require(!s.ready && s.failures == 3 && s.bytes == 0,
            "checksum, mismatched key, truncation, ordinary miss");
    io.request(keys);
    s = io.stats();
    require(!s.active && !s.queued && s.failures == 3, "bad entries back off");
}

void checkPriorities() {
    Scratch cache;
    std::vector<TileKey> keys;
    for (int i = 0; i < 44; ++i) {
        keys.push_back({10, 534, 362 + i});
        write(path(cache.path, keys.back()), fixture(keys.back()));
    }
    TileIO io(cache.path, false);
    io.request(keys);
    waitFor([&] { return io.stats().ready == 32; }, "ready queue reaches memory limit");
    auto s = io.stats();
    require(!s.active && s.queued == 12, "back pressure stops workers");
    auto selected = std::vector<TileKey>(keys.begin(), keys.begin() + 32);
    std::reverse(selected.begin(), selected.end());
    io.request(selected);
    auto first = io.pop();
    require(first && first->key == selected.front(), "decoded tiles follow changed camera priority");
    io.request(std::span(keys).last(1));
    waitFor([&] { return io.stats().ready == 1; }, "replacement priority");
    auto tile = io.pop();
    require(tile && tile->key == keys.back() && io.stats().hits == 33, "superseded ready tiles dropped");
    io.request(keys);
    io.request({});
    waitFor(
        [&] {
            auto current = io.stats();
            return !current.active && !current.queued && !current.ready;
        },
        "cancellation");

    // Interleave higher-priority misses with more than one ready queue of bundled hits.
    // No worker should reach the HTTP phase before exhausting the local work.
    TileIO seeded({}, true, 0, cache.path);
    keys.insert(keys.begin(), {{10, 10, 10}, {10, 10, 11}});
    seeded.request(keys);
    waitFor(
        [&] {
            seeded.request(keys);
            return seeded.stats().ready == 32;
        },
        "seed before network");
    auto stats = seeded.stats();
    require(stats.hits == 32 && stats.queued == 14 && stats.bytes == 0 && !stats.active && !stats.failures,
            "seeded tiles have priority over network misses");
    seeded.request({});
}

void checkBudget() {
    Scratch cache;
    auto file = path(cache.path, alps);
    auto second = path(cache.path, {10, 535, 362});
    auto size = fixture(alps).size();
    write(file, fixture(alps));
    write(second, fixture({10, 535, 362}));
    fs::last_write_time(file, fs::file_time_type::clock::now() - 2h);
    write(cache.path / "other.frog", Bytes(400, 42));
    // Only cache maintenance runs. Nothing is submitted for download.
    TileIO io(cache.path, true, size);
    waitFor([&] { return !fs::exists(file); }, "evict old cache entry");
    require(fs::exists(second) && fs::exists(cache.path / "other.frog"),
            "budget preserves recent and unowned files");
}

void checkLive() {
    Scratch cache;
    const TileKey keys[]{alps, alps};
    auto file = path(cache.path, alps);
    write(file, {0});
    std::optional<TilePixels> first;
    {
        TileIO io(cache.path, true);
        io.request(keys);
        waitFor(
            [&] {
                auto s = io.stats();
                return !s.active && !s.queued;
            },
            "real tile download", 20s);
        first = io.pop();
        auto s = io.stats();
        require(first && s.hits == 0 && s.downloads == 1 && s.bytes > 0, "real network pair");
        require(fs::file_size(file) == s.bytes + 28, "atomic replacement of bad cache file");
        auto [low, high] = std::minmax_element(first->heights.begin(), first->heights.end());
        constexpr double scale = TilePixels::unitsPerMetre;
        std::cout << "Alps tile, " << s.bytes << " bytes, " << *low / scale << " to " << *high / scale
                  << " m\n";
        require(*low < *high && *high / scale > 3000 && *high / scale < 5000, "Alpine elevation range");
    }
    TileIO replay(cache.path, false);
    replay.request(keys);
    waitFor([&] { return replay.stats().ready == 1; }, "offline replay");
    auto second = replay.pop();
    require(second && second->heights == first->heights && second->rgba == first->rgba,
            "bit-identical offline replay");
}
} // namespace

int main(int argc, char** argv) {
    try {
        checkSpikes();
        checkSignedSpikes();
        checkCoastalFill();
        checkGrade();
        checkCoastalRelief();
        checkSeed();
        checkInvalid();
        checkPriorities();
        checkBudget();
        if (argc == 2 && std::string_view(argv[1]) == "--live")
            checkLive();
        std::cout << "Tile tests passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
