// What a picture becomes on the GPU, by what it is for. The upload and whoever
// makes textures ready ahead of it (src/game/texture_ahead.cpp) go this one way.
#ifndef DAI_GPUTEX_SURFACE_HPP
#define DAI_GPUTEX_SURFACE_HPP

#include "mips.hpp"
#include "texture_data.hpp"

#include <string>

namespace gputex {

struct Purpose {
    const char *name;           // part of the cache key
    Content     content;
    bool        surface_map;    // worth compressing
    Format      compressed;
};

/* `use` is a dai_texture_use. */
const Purpose &purpose_of(int use);

/* The whole mip chain; in blocks and kept in the cache under `key` unless that
 * is empty or the picture is tiny. */
TextureData make_surface(const uint8_t *rgba, uint32_t w, uint32_t h, const Purpose &purpose, const std::string &key);

/* Sees to it that the cache has the texture of this picture file. Any thread;
 * one that asks for what another is making waits for it. */
void make_ready(const uint8_t *file, size_t size, int use);
/* The same, and it waits in memory for the upload that comes next (ready.hpp). */
void make_ready_now(const uint8_t *file, size_t size, int use);

} // namespace gputex

#endif
