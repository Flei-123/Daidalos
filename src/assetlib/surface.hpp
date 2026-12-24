// Downloaded pictures as the maps of one engine material.
#ifndef DAI_ASSETLIB_SURFACE_HPP
#define DAI_ASSETLIB_SURFACE_HPP

#include "source.hpp"

namespace daiasset {

struct File { std::string name; Bytes bytes; };

struct Surface {
    std::vector<File> files;        /* color, normal, orm, height: those the asset has */
    uint32_t width = 0, height = 0; /* of the colour map */
    double   relief_m = 0;          /* metres between height 0 and 1; 0 = no usable height */

    /* The file whose name starts with `map`, or "". */
    std::string file(const std::string &map) const;
};

/* Decodes every picture, so nothing unreadable reaches a project. */
bool make_surface(const Asset &asset, double tile_m, Surface *out, std::string *why);

} // namespace daiasset

#endif
