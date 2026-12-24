// The render effects test view: a hall at night with a polished checker floor,
// wall lamps, two mirrors, furniture and a flashlight.
#ifndef DAI_HALL_SCENE_HPP
#define DAI_HALL_SCENE_HPP

#include "dai_render.h"

#include <vector>

namespace hall {

struct Scene {
    std::vector<dai_render_instance> instances;
    std::vector<dai_light> lights;      // the flashlight is the first one
};

// Creates the textures and materials in `r` and lays the scene out.
Scene build(dai_renderer *r);
// Camera, ambient light and lamps for the next frame. `travel` walks that many
// metres down the hall; 0 is the reference view.
void set_view(dai_renderer *r, Scene *scene, float travel = 0.0f);

// Takes the picture that mirrors, brass and marble reflect, lit by the wall
// lamps. Call set_view() before, for the rest of the light, and again after it.
bool take_reflections(dai_renderer *r, const Scene &scene);

} // namespace hall

#endif
