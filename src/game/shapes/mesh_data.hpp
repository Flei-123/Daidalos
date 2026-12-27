// Triangles the engine makes up itself (wires, bulbs, mud, litter), before they go to the GPU.
#ifndef DAI_GAME_MESH_DATA_HPP
#define DAI_GAME_MESH_DATA_HPP

#include "dai_render.h"

#include <cstdint>
#include <vector>

namespace daigame {

struct MeshData {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t> indices;

    void triangle(dai_vec3 a, dai_vec3 b, dai_vec3 c, dai_vec3 normal_a, dai_vec3 normal_b, dai_vec3 normal_c);
    // One normal for all corners, the one the winding gives.
    void flat(dai_vec3 a, dai_vec3 b, dai_vec3 c);
    dai_mesh upload(dai_renderer *r) const;     // 0 when empty
};

}  // namespace daigame

#endif
