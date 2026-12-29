// From the published text files to a Pack.
#ifndef DAI_HUMAN_PACK_BUILD_HPP
#define DAI_HUMAN_PACK_BUILD_HPP

#include "archive.hpp"
#include "pack.hpp"

namespace daihuman {

/* A Wavefront mesh: quads or triangles with their own list of UVs. */
struct ObjMesh {
    std::vector<V3>                          points;   /* metres; the files count in decimetres */
    std::vector<Uv>                          uvs;
    std::map<std::string, std::vector<Quad>> groups;
};
bool read_obj(const Bytes &file, ObjMesh *out, std::string *why);

/* `core` holds the body, its shapes and its bones; every further archive adds the
 * shapes in its targets/ folder. */
bool build_pack(const Archive &core, const std::vector<const Archive *> &more, Pack *out, std::string *why);

} // namespace daihuman

#endif
