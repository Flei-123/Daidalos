// What all made shapes share in the running game.
#include "../game_state.hpp"

namespace daigame {

void place_worn(dai_node node, WornMeshes *worn) {
    dai_vec3 scale{ 1, 1, 1 };
    dai_doc_world_transform(state().doc, node, &worn->position, &worn->rotation, &scale);
    live_transform(node, &worn->position, &worn->rotation);
}

uint32_t add_made_shapes(uint32_t count) {
    State &g = state();
    count = add_worn(g.strings_of_light, g.instances, count);
    return add_worn(g.dirty_grounds, g.instances, count);
}

uint32_t add_fresh_shapes(uint32_t count) { return add_worn(state().slimes, state().instances, count); }

void release_made_shapes() {
    State &g = state();
    for (std::vector<WornMeshes> *all : { &g.strings_of_light, &g.dirty_grounds, &g.slimes }) {
        for (WornMeshes &worn : *all) worn.release(g.renderer);
        all->clear();
    }
}

}  // namespace daigame
