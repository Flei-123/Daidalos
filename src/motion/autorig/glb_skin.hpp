// The file side of auto rigging: the meshes of a .glb in model space, and the
// same file written again with a skeleton around them.
#ifndef DAI_MOTION_AUTORIG_GLB_SKIN_HPP
#define DAI_MOTION_AUTORIG_GLB_SKIN_HPP

#include "../../modelling/mesh.hpp"
#include "../../modelling/skeleton.hpp"
#include "../glb_file.hpp"

#include <string>
#include <vector>

namespace daimotion {
namespace autorig {

struct Part {
    int node = 0, mesh = 0, primitive = 0;
    bool moved = false;   /* the node placed it: directions were rewritten */
    std::vector<daimodel::V3> pos, nrm;
    std::vector<uint32_t>     indices;
};

bool read_parts(glbfile::File &f, std::vector<Part> &out, std::string *err);

/* `skin` holds the weights of every part's vertices in the order of `parts`. */
bool write_skinned(glbfile::File &f, const std::vector<Part> &parts, const daimodel::Skeleton &skeleton,
                   const std::vector<daimodel::Weights> &skin, const std::string &out, std::string *err);

} // namespace autorig
} // namespace daimotion

#endif
