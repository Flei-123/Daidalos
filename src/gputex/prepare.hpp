// From a picture to the texture that goes to the GPU: decoded, with mips, block compressed and
// kept on disk. No renderer in here, so it runs on any thread.
#ifndef DAI_GPUTEX_PREPARE_HPP
#define DAI_GPUTEX_PREPARE_HPP

#include "mips.hpp"
#include "texture_data.hpp"

#include <functional>
#include <string>

namespace gputex {

struct Purpose {
    const char *name;           // part of the cache key
    Content     content;
    Format      compressed;
    bool        compress;
};

struct Prepared {
    TextureData texture;
    std::string why;            // what is wrong with the file, may be set although it was read
    bool        ok = false;
};

// Where the pixels come from; only asked when the cache has nothing.
using Decode = std::function<bool(const uint8_t **rgba, uint32_t *w, uint32_t *h)>;

/* `source` is what the picture is recognised by in the cache. */
bool prepare(const uint8_t *source, size_t size, const Purpose &purpose, const Decode &decode, TextureData *out);
/* The same for a picture file. */
Prepared prepare_file(const uint8_t *file, size_t size, const Purpose &purpose);
/* Sees to it that the cache has the texture of this picture file. */
void keep_file(const uint8_t *file, size_t size, const Purpose &purpose);

} // namespace gputex

#endif
