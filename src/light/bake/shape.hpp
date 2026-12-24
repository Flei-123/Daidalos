// From a mesh as the renderer stores it to a shape in metres. In here rather
// than with the callers because this folder is compiled without fused
// multiply-add, so the numbers do not depend on the machine.
#ifndef DAI_LIGHT_SHAPE_HPP
#define DAI_LIGHT_SHAPE_HPP

#include "bake.hpp"

#include "dai_render.h"

namespace dailight {

/* `scale` and `stretch` are dai_render_instance.scale and .param. */
daimodel::TriMesh in_metres(const std::vector<dai_vertex> &vertices, const std::vector<uint32_t> &indices,
                            dai_vec3 scale, float stretch);

} // namespace dailight

#endif
