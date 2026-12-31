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

/* Beyond the limit the files unused for longest go, down to the target. One game
 * may need 2 GB: a target below that makes it start over each time it is played. */
const uint64_t SIZE_LIMIT = 8192ull << 20, SIZE_TARGET = 6144ull << 20;

fs::path file_of(const std::string &key) { return fs::path(cache_dir()) / (key + ".ktx2"); }

/* Last use is the file's time: cache_load touches what it reads. */
void trim() {
    struct Entry { fs::path path; fs::file_time_type used; uint64_t size; };
    std::vector<Entry> entries;
    std::error_code failed;
    uint64_t total = 0;
    for (fs::directory_iterator it(cache_dir(), failed), end; !failed && it != end; it.increment(failed)) {
        std::error_code gone;
        const Entry e = { it->path(), it->last_write_time(gone), it->file_size(gone) };
        if (gone || e.path.extension() != ".ktx2") continue;
        entries.push_back(e);
        total += e.size;
    }
    if (total <= SIZE_LIMIT) return;
    std::sort(entries.begin(), entries.end(), [](const Entry &a, const Entry &b) { return a.used < b.used; });
    for (const Entry &e : entries) {
        if (total <= SIZE_TARGET) return;
        fs::remove(e.path, failed);
        total -= e.size;
    }
}

} // namespace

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
    std::call_once(trimmed, trim);
    /* Written beside its name and moved there, so that two programs starting at
     * once never read half a file. */
    const fs::path path = file_of(key);
    fs::path draft = path;
    draft += "." + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".part";
    const std::vector<uint8_t> file = write_ktx2(texture);
    FILE *f = daifile::open(draft.u8string().c_str(), "wb");
    if (!f) return;
    const bool written = std::fwrite(file.data(), 1, file.size(), f) == file.size();
    if (std::fclose(f) == 0 && written) fs::rename(draft, path, failed);
    if (!written || failed) fs::remove(draft, failed);
}

} // namespace gputex
