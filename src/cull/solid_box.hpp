// Which meshes may hide others, and boxes that stand side by side as one.
#ifndef DAI_CULL_SOLID_BOX_HPP
#define DAI_CULL_SOLID_BOX_HPP

#include "occlusion.hpp"

#include <cstddef>

namespace daicull {

// True if the triangles are the closed surface of their bounding box; then
// `lo` and `hi` are it. `positions` is the first vertex's x, `stride` in bytes.
bool is_solid_box(const float *positions, size_t stride, uint32_t vertex_count, const uint32_t *indices,
                  uint32_t index_count, dai_vec3 *lo, dai_vec3 *hi);

// Boxes of the same turn that share a whole face become one: a wall of many
// pieces has no seams to see through. The volume stays exactly the same.
void join_boxes(std::vector<Box> *boxes);

}  // namespace daicull
#endif
