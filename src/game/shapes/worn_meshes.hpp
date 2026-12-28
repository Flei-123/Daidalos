// Made meshes and materials a node wears, at most one draw per part.
#ifndef DAI_GAME_WORN_MESHES_HPP
#define DAI_GAME_WORN_MESHES_HPP

#include "dai_doc.h"
#include "dai_render.h"

#include <string>
#include <vector>

namespace daigame {

struct WornMeshes {
    static const int PARTS = 6;
    dai_node node = DAI_INVALID_NODE;
    std::string key;                    // what it was made of
    std::string content;                // what the meshes show now, for those that change while they are worn
    dai_mesh meshes[PARTS] = {};
    dai_material materials[PARTS] = {};
    std::vector<dai_vec3> marks;        // places the maker wants to remember, node space
    dai_vec3 position{};
    dai_quat rotation{ 0, 0, 0, 1 };

    void wear(dai_renderer *r, int part, const dai_material_desc &look);    // create or update
    void release(dai_renderer *r);
};

// The one of `node` made of `key` out of `old`, else a fresh one. `made` says which.
WornMeshes take_worn(std::vector<WornMeshes> &old, dai_node node, const std::string &key, bool *made);
uint32_t add_worn(const std::vector<WornMeshes> &all, std::vector<dai_render_instance> &instances, uint32_t count);

}  // namespace daigame

#endif
