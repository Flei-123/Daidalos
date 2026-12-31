#include "picture.hpp"

#include "compress.hpp"
#include "reference.hpp"

#include "../dai_png.hpp"

namespace gputex {

bool read_picture(const uint8_t *file, size_t size, Picture *out, std::string *err) {
    if (is_prepared(file, size)) {
        TextureData texture;
        if (!read_prepared(file, size, &texture, err)) return false;
        out->w = texture.levels[0].w;
        out->h = texture.levels[0].h;
        out->rgba = decompress(texture);
        return true;
    }
    char why[256] = { 0 };
    const bool ok = daiimg::read_png(file, size, out->rgba, &out->w, &out->h, why, sizeof(why));
    if (err) *err = why;
    return ok;
}

} // namespace gputex
