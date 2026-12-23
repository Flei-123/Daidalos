// The baked maps as files beside their graph: beton.daitex gives
// beton_basecolor.png, beton_orm.png, beton_normal.png and, when it glows,
// beton_emissive.png.
#ifndef DAI_DAITEX_MAPS_HPP
#define DAI_DAITEX_MAPS_HPP

#include "bake.hpp"

namespace daitex {

struct MapFile {
    const char *suffix;
    std::vector<uint8_t> Bake::*pixels;
};
const std::vector<MapFile> &map_files();

/* "dir/beton.daitex", "_orm.png" -> "dir/beton_orm.png" */
std::string map_path(const std::string &daitex_path, const char *suffix);

/* Writes every map the bake has, or reports the one that failed. */
bool write_maps(const Bake &b, const std::string &daitex_path, std::string *err);

/* One number for all maps. Tools print it, so two machines are compared by
 * reading one line. */
uint64_t digest(const Bake &b);

/* The base colour at `size` x `size`, RGBA8, point sampled: a filtered
 * thumbnail of a noise is a grey square. */
void preview(const Bake &b, uint32_t size, std::vector<uint8_t> *out);

} // namespace daitex

#endif
