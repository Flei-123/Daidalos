#include "prepare.hpp"

#include "cache.hpp"
#include "compress.hpp"
#include "picture.hpp"

namespace gputex {

namespace {

// Below this a picture costs next to nothing, and a ramp of a few pixels is
// worth more than its bytes.
const uint32_t SMALLEST_COMPRESSED = 64 * 64;

} // namespace

bool prepare(const uint8_t *source, size_t size, const Purpose &purpose, const Decode &decode, TextureData *out) {
    const std::string key = purpose.compress ? cache_key(source, size, purpose.name) : "";
    if (purpose.compress && cache_load(key, out)) return true;
    const uint8_t *rgba = nullptr;
    uint32_t w = 0, h = 0;
    if (!decode(&rgba, &w, &h)) return false;
    *out = build_mips(rgba, w, h, purpose.content);
    if (purpose.compress && w * h >= SMALLEST_COMPRESSED) {
        *out = compress(*out, purpose.compressed);
        cache_store(key, *out);
    }
    return true;
}

Prepared prepare_file(const uint8_t *file, size_t size, const Purpose &purpose) {
    Prepared made;
    Picture picture;
    made.ok = prepare(file, size, purpose, [&](const uint8_t **rgba, uint32_t *w, uint32_t *h) {
        const bool read = read_picture(file, size, &picture, &made.why);
        *rgba = picture.rgba.data();
        *w = picture.w;
        *h = picture.h;
        return read;
    }, &made.texture);
    return made;
}

void keep_file(const uint8_t *file, size_t size, const Purpose &purpose) {
    if (!cache_has(cache_key(file, size, purpose.name))) prepare_file(file, size, purpose);
}

} // namespace gputex
