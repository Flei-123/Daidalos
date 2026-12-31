// What a scene holds in the renderer, given back when the run leaves it: what only that scene
// used goes, what the next one names stays loaded. Whatever keeps GPU handles of its own
// belongs in release_left_scene, or the renderer fills up over a long run.
#include "game_state.hpp"
#include "loading.hpp"
#include "scene_names.hpp"

namespace daigame {

// Before anything of `next` is loaded: old and new together need not fit.
void release_left_scene(const dai_doc *next) {
    State &g = state();
    release_land();
    loading_step();
    release_reflections();
    loading_step();
    release_baked_light();
    loading_step();
    release_glows();            // they wear parts of the models that may go
    loading_step();
    release_made_shapes();
    loading_step();
    g.faces = FaceNodes();      // counts the models to notice a change
    if (!g.renderer) return;
    Named named = named_by(next);
    release_assets(named.models);
    loading_step();
    add_worn_materials(&named.materials);       // of the models that stayed
    release_materials(named.materials);
    loading_step();
}

}  // namespace daigame
