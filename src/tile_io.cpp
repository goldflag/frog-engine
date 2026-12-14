#include "tile_io.hpp"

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
// Some high-zoom Terrarium pages contain adjacent overshoots and undershoots
// of hundreds of metres on otherwise level ground. Only correct samples near
// such pairs. Retain cliffs, isolated summits and the unmodified disk record.
void TilePixels::repairElevationSpikes() {
    if (key.z < 11 || heights.size() != 256 * 256)
        return;
    constexpr int radius = 6;
    std::vector<std::pair<int, uint16_t>> fixes;
    for (int y = radius; y < 256 - radius; ++y) {
        for (int x = radius; x < 256 - radius; ++x) {
            int index = y * 256 + x;
            int h = heights[index];
            if (std::abs(h - heights[index + 1]) < 160 && std::abs(h - heights[index - 1]) < 160 &&
                std::abs(h - heights[index + 256]) < 160 && std::abs(h - heights[index - 256]) < 160)
                continue;
            constexpr int side = 2 * radius + 1;
            std::array<uint16_t, side * side> patch;
            auto next = patch.begin();
            for (int row = -radius; row <= radius; ++row)
                next = std::copy_n(heights.data() + index + row * 256 - radius, side, next);
            auto [low, high] = std::minmax_element(patch.begin(), patch.end());
            if (*high - *low < 850)
                continue;
            std::sort(patch.begin(), patch.end());
            int mid = patch[patch.size() / 2];
            if (patch[patch.size() * 3 / 4] - patch[patch.size() / 4] < 100 && mid - patch.front() > 300 &&
                patch.back() - mid > 300 && std::abs(h - mid) > 135)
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

constexpr size_t maxJobs = 512;
constexpr size_t maxReady = 32; // 12 MiB including tiles still decoding
constexpr size_t maxBody = 512 * 1024;
constexpr size_t headerSize = 28;

bool valid(TileKey k) {
    return k.z >= 6 && k.z <= 13 && k.x >= 0 && k.x < (1 << k.z) && k.y >= 0 && k.y < (1 << k.z);
}

struct Hash {
    size_t operator()(TileKey k) const {
        // Nearby tiles share rows. Mix before indexing even a power-of-two bucket count.
        uint32_t packed = (uint32_t(k.z) << 26) | (uint32_t(k.x) << 13) | uint32_t(k.y);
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

bool decode(Span jpg, Span png, TilePixels& out) {
    // EOX can return indexed PNG over the ocean, including for .jpg requests.
    auto isPng = [](Span s) {
        return s.size() >= 32 && read32(s.data()) == 0x474e5089u &&
               read32(s.data() + s.size() - 8) == 0x444e4549u;
    };
    bool isJpeg = jpg.size() >= 4 && jpg[0] == 0xff && jpg[1] == 0xd8 && jpg[jpg.size() - 2] == 0xff &&
                  jpg.back() == 0xd9;
    if ((!isJpeg && !isPng(jpg)) || !isPng(png))
        return false;
    auto image = [](Span data, int channels) {
        int w{}, h{};
        std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
            stbi_load_from_memory(data.data(), int(data.size()), &w, &h, nullptr, channels), stbi_image_free);
        if (w != 256 || h != 256)
            pixels.reset();
        return pixels;
    };
    auto terrain = image(png, STBI_rgb);
    auto photo = image(jpg, STBI_rgb_alpha);
    if (!terrain || !photo)
        return false;
    out.rgba.assign(photo.get(), photo.get() + 256 * 256 * 4);
    out.heights.resize(256 * 256);
    const auto* p = terrain.get();
    for (auto& height : out.heights) {
        // Terrarium's low byte is fractional. Round to whole metres and clamp bathymetry.
        int metres = int(p[0]) * 256 + p[1] - 32768 + (p[2] >= 128);
        height = uint16_t(std::max(0, metres));
        p += 3;
    }
    out.repairElevationSpikes();
    return true;
}

enum class Lookup { Missing, Corrupt, Hit };

class Cache {
    struct Entry {
        uint64_t bytes;
        fs::file_time_type touched;
    };
    fs::path root;
    uint64_t limit, used{};
    std::mutex indexMutex; // Never acquired on the render thread.
    std::unordered_map<TileKey, Entry, Hash> entries;

    fs::path path(TileKey k) const {
        return root / std::to_string(k.z) / std::to_string(k.x) / (std::to_string(k.y) + ".frog");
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
    Cache(fs::path root, uint64_t limit) : root(std::move(root)), limit(limit) {}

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
                if (it.depth() == 0 ? n < 6 || n > 13 : n < 0 || n >= (1 << 13))
                    it.disable_recursion_pending();
                continue;
            }
            it.disable_recursion_pending();
            if (p.extension() != ".frog")
                continue;
            TileKey key{number(p.parent_path().parent_path().filename()), number(p.parent_path().filename()),
                        number(p.stem())};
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

    Lookup load(TilePixels& out) {
        if (root.empty())
            return Lookup::Missing;
        auto file = path(out.key);
        std::ifstream in(file, std::ios::binary | std::ios::ate);
        if (!in)
            return Lookup::Missing;
        const auto size = std::streamoff(in.tellg());
        if (size <= std::streamoff(headerSize) || size > std::streamoff(headerSize + 2 * maxBody))
            return Lookup::Corrupt;
        Bytes bytes(static_cast<size_t>(size));
        if (!in.seekg(0).read(reinterpret_cast<char*>(bytes.data()), size))
            return Lookup::Corrupt;
        const auto* p = bytes.data();
        Span payload = Span(bytes).subspan(headerSize);
        const uint32_t jpg = read32(p + 16), png = read32(p + 20);
        if (read32(p) != 0x31304746u || read32(p + 4) != uint32_t(out.key.z) ||
            read32(p + 8) != uint32_t(out.key.x) || read32(p + 12) != uint32_t(out.key.y) || jpg > maxBody ||
            png > maxBody || jpg + png != payload.size() || read32(p + 24) != checksum(payload) ||
            !decode(payload.first(jpg), payload.subspan(jpg), out))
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
        write32(p, 0x31304746u); // FG01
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

// One client per worker, retaining the TLS sessions for both sources. Each response
// has a strict size limit. A server asking for less traffic slows down all requests.
constexpr const char* hosts[] = {"tiles.maps.eox.at", "elevation-tiles-prod.s3.amazonaws.com"};

#ifdef _WIN32
struct HttpCloser {
    void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
};
using HttpHandle = std::unique_ptr<void, HttpCloser>;

class Client {
    HttpHandle session;
    HttpHandle connections[2];

  public:
    Client()
        : session(WinHttpOpen(L"FrogEngine/0.2", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                              WINHTTP_NO_PROXY_BYPASS, 0)) {
        if (session)
            WinHttpSetTimeouts(session.get(), 2000, 3000, 3000, 4000);
    }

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
        if (!request ||
            !WinHttpSetOption(request.get(), WINHTTP_OPTION_REDIRECT_POLICY, &redirects, sizeof(redirects)) ||
            !WinHttpSendRequest(request.get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0,
                                0, 0) ||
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
                data.size() + n > maxBody)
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

    static size_t append(char* src, size_t size, size_t count, void* user) {
        auto& data = *static_cast<Bytes*>(user);
        if (!size || count > (maxBody - data.size()) / size)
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
            curl_easy_setopt(handle, CURLOPT_USERAGENT, "FrogEngine/0.2");
            curl_easy_setopt(handle, CURLOPT_NOSIGNAL, 1L);
            curl_easy_setopt(handle, CURLOPT_CONNECTTIMEOUT_MS, 3000L);
            curl_easy_setopt(handle, CURLOPT_TIMEOUT_MS, 8000L);
            curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, append);
            curl_easy_setopt(handle, CURLOPT_MAXFILESIZE, long(maxBody));
        }
    }

    ~Client() {
        if (handle)
            curl_easy_cleanup(handle);
        if (pool)
            curl_multi_cleanup(pool);
    }

    long get(int source, const std::string& path, Bytes& data, const std::atomic_bool& cancelled) {
        if (!handle || !pool || cancelled)
            return 0;
        std::string url = std::string("https://") + hosts[source] + path;
        curl_easy_setopt(handle, CURLOPT_URL, url.c_str());
        curl_easy_setopt(handle, CURLOPT_WRITEDATA, &data);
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

Transfer fetch(TilePixels& tile, Client* client, Cache& cache, Cache& seed,
               const std::atomic_bool& cancelled) {
    Transfer result;
    if (!client) {
        result.lookup = cache.load(tile);
        if (result.lookup != Lookup::Hit && !cancelled) {
            auto fallback = seed.load(tile);
            if (fallback != Lookup::Missing)
                result.lookup = fallback;
        }
        return result;
    }
    auto z = std::to_string(tile.key.z), x = std::to_string(tile.key.x), y = std::to_string(tile.key.y);
    const std::string photo = "/wmts/1.0.0/s2cloudless_3857/default/g/" + z + "/" + y + "/" + x + ".jpg";
    const std::string dem = "/terrarium/" + z + "/" + x + "/" + y + ".png";
    Bytes jpg, png;
    result.status = client->get(0, photo, jpg, cancelled);
    if (result.status == 200 && !cancelled)
        result.status = client->get(1, dem, png, cancelled);
    result.received = jpg.size() + png.size();
    if (result.status == 200 && !cancelled && decode(jpg, png, tile)) {
        result.downloaded = true;
        cache.store(tile.key, jpg, png);
    }
    return result;
}
} // namespace

struct TileIO::Impl {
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
    std::mutex mutex;
    std::condition_variable wake;
    std::atomic_bool stopping{};
    std::array<Worker, 2> workers;
    std::vector<TileKey> pending;
    std::unordered_set<TileKey, Hash> network; // Subset of pending that missed both local sources.
    std::vector<TilePixels> ready;
    std::unordered_map<TileKey, Retry, Hash> retries;
    Clock::time_point pauseUntil{};
    int networkErrors{};
    TileIoStats counts;

    Impl(fs::path dir, bool online, uint64_t limit, fs::path packaged)
        : online(online), cache(std::move(dir), online ? limit : 0), seed(std::move(packaged), 0) {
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
            const bool canDownload = remote && Clock::now() >= pauseUntil;
            lock.unlock();

            TilePixels tile{key, {}, {}};
            Transfer result;
            try {
                if (!remote || canDownload)
                    result = fetch(tile, canDownload ? &*client : nullptr, cache, seed, worker.cancel);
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
            if (!remote && online && result.lookup != Lookup::Hit) {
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
                retry.until = std::max(pauseUntil, Clock::now() + (online ? 1s * (1 << retry.tries) : 30s));
            }
        }
    }
};

TileIO::TileIO(fs::path cache, bool online, uint64_t diskBudget, fs::path seed)
    : impl(std::make_unique<Impl>(std::move(cache), online, diskBudget, std::move(seed))) {
}
TileIO::~TileIO() = default;

void TileIO::request(std::span<const TileKey> missing) {
    std::unordered_set<TileKey, Hash> wanted;
    std::vector<TileKey> jobs;
    wanted.reserve(std::min(maxJobs, missing.size()));
    jobs.reserve(std::min(maxJobs, missing.size()));
    for (auto key : missing) {
        if (valid(key) && wanted.insert(key).second)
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
                std::find_if(first, s.ready.end(), [&](const TilePixels& tile) { return tile.key == key; });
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
        start = !s.pending.empty() && s.ready.size() + s.counts.active < maxReady;
    }
    if (start)
        s.wake.notify_all();
}

std::optional<TilePixels> TileIO::pop() {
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

TileIoStats TileIO::stats() const {
    auto& s = *impl;
    std::scoped_lock lock(s.mutex);
    auto result = s.counts;
    result.queued = int(s.pending.size());
    result.ready = int(s.ready.size());
    return result;
}
} // namespace frog
