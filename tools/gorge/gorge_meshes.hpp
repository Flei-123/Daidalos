// Procedural rock and tree meshes for the gorge test scene.
#ifndef DAI_GORGE_MESHES_HPP
#define DAI_GORGE_MESHES_HPP

#include "dai_render.h"

#include <vector>

namespace gorge {

struct Geometry {
    std::vector<dai_vertex> verts;
    std::vector<uint32_t> idx;
};

// A lumpy boulder of radius ~1. `detail` 0..3 subdivisions of an octahedron.
Geometry rock(int detail);
// A conifer about 2 units tall with its base at y = -1. `sides` per cone.
Geometry conifer(int sides);
// One mesh with levels of detail, finest first; `screens[i]` is the switch
// point of level i + 1 (see dai_mesh_lod_level::screen_size).
dai_mesh upload(dai_renderer *r, const std::vector<Geometry> &levels, const std::vector<float> &screens);

} // namespace gorge

#endif
