#include "cache.hpp"

#include "../dai_cache_dir.hpp"
#include "../dai_file.hpp"
#include "compress.hpp"
#include "ktx2.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>

namespace gputex {

namespace {

namespace fs = std::filesystem;

/* Beyond the limit the files unused for longest go, down to the target. */
const uint64_t SIZE_LIMIT = 2048ull << 20, SIZE_TARGET = 1024ull << 20;
/* A game larger than the limit must not lose what it is drawing with: what was read or written
 * since this program started stays (cache_load touches what it reads), and so does what was used
 * in the days before, such as the scenes of that game not yet visited this time. */
const auto IN_USE = std::chrono::hours(24 * 7);

fs::path file_of(const std::string &key) { return fs::path(cache_dir()) / (key + ".ktx2"); }

} // namespace

void cache_trim(const std::string &dir, uint64_t limit, uint64_t target) {
    struct Entry { fs::path path; fs::file_time_type used; uint64_t size; };
    std::vector<Entry> entries;
    std::error_code failed;
    uint64_t total = 0;
    for (fs::directory_iterator it(fs::u8path(dir), failed), end; !failed && it != end; it.increment(failed)) {
        std::error_code gone;
        const Entry e = { it->path(), it->last_write_time(gone), it->file_size(gone) };
        if (gone || e.path.extension() != ".ktx2") continue;
        entries.push_back(e);
        total += e.size;
    }
    if (total <= limit) return;
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.used < b.used; });
    const fs::file_time_type in_use = fs::file_time_type::clock::now() - IN_USE;
    for (const Entry &e : entries) {
        if (total <= target || e.used >= in_use) return;    // oldest first: the rest is newer still
        fs::remove(e.path, failed);
        total -= e.size;
    }
}

std::string cache_dir() {
    const std::string chosen = daicache::env("DAI_TEXTURE_CACHE");
    if (!chosen.empty()) return chosen == "off" ? "" : chosen;
    return daicache::user_dir("textures");
}

std::string cache_key(const uint8_t *source, size_t size, const std::string &purpose) {
    uint64_t hash = 1469598103934665603ull;
    // eight bytes at a time: a scene has hundreds of megabytes of pictures. The shift
    // brings the high bits back down, which a product alone never does
    auto add = [&](uint64_t v) { hash = (hash ^ v) * 0x9E3779B97F4A7C15ull; hash ^= hash >> 32; };
    for (char c : purpose) add((uint8_t)c);
    size_t i = 0;
    for (uint64_t word; i + sizeof(word) <= size; i += sizeof(word)) {
        std::memcpy(&word, source + i, sizeof(word));
        add(word);
    }
    for (; i < size; ++i) add(source[i]);
    char name[64];
    std::snprintf(name, sizeof(name), "%016llx-%llx-v%u", (unsigned long long)hash, (unsigned long long)size,
                  ENCODER_VERSION);
    return name;
}

bool cache_has(const std::string &key) {
    std::error_code failed;
    return !cache_dir().empty() && fs::exists(file_of(key), failed);
}

bool cache_load(const std::string &key, TextureData *out) {
    if (cache_dir().empty()) return false;
    std::vector<uint8_t> file;
    const fs::path path = file_of(key);
    if (!daifile::read(path.u8string().c_str(), &file) || !read_ktx2(file.data(), file.size(), out, nullptr)) return false;
    std::error_code ignored;
    fs::last_write_time(path, fs::file_time_type::clock::now(), ignored);
    return true;
}

void cache_store(const std::string &key, const TextureData &texture) {
    const std::string dir = cache_dir();
    if (dir.empty()) return;
    std::error_code failed;
    fs::create_directories(dir, failed);
    static std::once_flag trimmed;
    std::call_once(trimmed, cache_trim, dir, SIZE_LIMIT, SIZE_TARGET);
    const std::vector<uint8_t> file = write_ktx2(texture);
    daifile::replace(file_of(key).u8string(), file.data(), file.size());
}

} // namespace gputex
