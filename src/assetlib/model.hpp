// A downloaded model as the .glb files of the engine: metres, a triangle budget
// and coarser levels inside each file.
#ifndef DAI_ASSETLIB_MODEL_HPP
#define DAI_ASSETLIB_MODEL_HPP

#include "surface.hpp"

namespace daiasset {

struct ModelReport {
    std::string file;
    std::vector<size_t> triangles;         /* per level, finest first */
    double size_m[3] = { 0, 0, 0 };
};

/* One file per piece of a collection, <id>.glb or <id>_<variant>.glb. A piece
 * with more than `triangles` is reduced to that. */
bool make_model(const Asset &asset, size_t triangles, std::vector<File> *files, std::vector<ModelReport> *reports,
                std::vector<std::string> *warnings, std::string *why);

} // namespace daiasset

#endif
