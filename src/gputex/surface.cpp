#include "surface.hpp"

#include "cache.hpp"
#include "compress.hpp"
#include "ktx2.hpp"
#include "picture.hpp"
#include "ready.hpp"

#include <condition_variable>
#include <mutex>
#include <set>
#include <string>

namespace gputex {

namespace {

// Below this a picture costs next to nothing, and a ramp of a few pixels is
// worth more than its bytes.
const uint32_t SMALLEST_COMPRESSED = 64 * 64;

/* Holds a key while its texture is made. */
class Making {
public:
    explicit Making(const std::string &key) : key_(key) {
        std::unique_lock<std::mutex> lock(mutex());
        changed().wait(lock, [&] { return !keys().count(key_); });
        keys().insert(key_);
    }
    ~Making() {
        { std::lock_guard<std::mutex> lock(mutex()); keys().erase(key_); }
        changed().notify_all();
    }
    Making(const Making &) = delete;
    Making &operator=(const Making &) = delete;

private:
    static std::mutex &mutex() { static std::mutex m; return m; }
    static std::condition_variable &changed() { static std::condition_variable c; return c; }
    static std::set<std::string> &keys() { static std::set<std::string> k; return k; }
    const std::string key_;
};

} // namespace

const Purpose &purpose_of(int use) {
    static const Purpose purposes[] = {
        { "values", Content::DATA, false, Format::RGBA8 },
        { "picture", Content::COLOUR, false, Format::RGBA8 },
        { "colour", Content::COLOUR, true, Format::BC7 },
        { "data", Content::DATA, true, Format::BC7 },
        { "normal", Content::NORMAL, true, Format::BC5 },
        { "foliage", Content::COVERED, true, Format::BC7 },
    };
    const int count = (int)(sizeof(purposes) / sizeof(purposes[0]));
    return purposes[use >= 0 && use < count ? use : 0];
}

TextureData make_surface(const uint8_t *rgba, uint32_t w, uint32_t h, const Purpose &purpose, const std::string &key) {
    const TextureData plain = build_mips(rgba, w, h, purpose.content);
    if (key.empty() || w * h < SMALLEST_COMPRESSED) return plain;
    TextureData blocks = compress(plain, purpose.compressed);
    cache_store(key, blocks);
    return blocks;
}

void make_ready(const uint8_t *file, size_t size, int use) {
    const Purpose &purpose = purpose_of(use);
    if (!purpose.surface_map || is_ktx2(file, size)) return;
    const std::string key = cache_key(file, size, purpose.name);
    const Making making(key);
    if (cache_has(key)) return;
    Picture picture;
    if (read_picture(file, size, &picture, nullptr)) make_surface(picture.rgba.data(), picture.w, picture.h, purpose, key);
}

void make_ready_now(const uint8_t *file, size_t size, int use) {
    const Purpose &purpose = purpose_of(use);
    if (!purpose.surface_map || is_ktx2(file, size)) return;
    const std::string key = cache_key(file, size, purpose.name);
    const Making making(key);
    TextureData texture;
    Picture picture;
    if (!cache_load(key, &texture)) {
        if (!read_picture(file, size, &picture, nullptr)) return;
        texture = make_surface(picture.rgba.data(), picture.w, picture.h, purpose, key);
    }
    ready_put(key, std::move(texture));
}

} // namespace gputex
