// The dragon flight test view: misty gorge, lake, forest, falls, low sun.
#ifndef DAI_GORGE_SCENE_HPP
#define DAI_GORGE_SCENE_HPP

#include "dai_render.h"

#include <vector>

namespace gorge {

struct Scene {
    std::vector<dai_render_instance> instances;
    std::vector<dai_particle> spray;   // the waterfalls
};

// Creates the meshes and materials in `r` and lays the scene out.
Scene build(dai_renderer *r);
// Camera, sun, sky, fog and the particles for the next frame.
void set_view(dai_renderer *r, const Scene &scene);

} // namespace gorge

#endif
