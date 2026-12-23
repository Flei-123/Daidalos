// The baked maps as files beside their graph: beton.daitex gives
// beton_basecolor.png, beton_orm.png, beton_normal.png and, when it glows,
// beton_emissive.png; a "detail" graph gives beton_detail.png alone. Every file carries a stamp of what it was baked from.
#ifndef DAI_DAITEX_MAPS_HPP
#define DAI_DAITEX_MAPS_HPP

#include "bake.hpp"

namespace daitex {

struct MapFile {
    const char *suffix;
    std::vector<uint8_t> Bake::*pixels;
    bool      (*wanted)(const Graph &g);
};
const std::vector<MapFile> &map_files();

/* "dir/beton.daitex", "_orm.png" -> "dir/beton_orm.png" */
std::string map_path(const std::string &daitex_path, const char *suffix);

/* The files a graph bakes to, in the order of map_files(). */
std::vector<std::string> map_paths(const Graph &g, const std::string &daitex_path);

struct MapsResult {
    uint32_t size = 0;
    uint64_t digest = 0;
    bool     baked = false;       /* false: the files were up to date */
};

/* Makes the files say what the graph says. They are left alone when their
 * stamps already match: the content decides, not the clock, so a fresh git
 * checkout or a copied project bakes nothing. */
bool update_maps(const Graph &g, const std::string &daitex_path, MapsResult *result, std::string *err);

/* One number for all maps. Tools print it, so two machines are compared by
 * reading one line. */
uint64_t digest(const Bake &b);

/* The first map on disk at `size` x `size`, RGBA8, point sampled: a filtered
 * thumbnail of a noise is a grey square. */
bool preview(const Graph &g, const std::string &daitex_path, uint32_t size, std::vector<uint8_t> *out);

} // namespace daitex

#endif
