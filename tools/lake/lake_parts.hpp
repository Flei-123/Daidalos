// The parts lake_scene.cpp puts together. Each adds its things to the scene;
// false = the renderer refused something.
#ifndef DAI_LAKE_PARTS_HPP
#define DAI_LAKE_PARTS_HPP

#include "geometry.hpp"
#include "lake_scene.hpp"

namespace lake {

// Levels of detail, finest first; `screens` holds the size each later one starts at.
dai_mesh upload(dai_renderer *r, const std::vector<Geometry> &levels, const std::vector<float> &screens);

bool add_land(dai_renderer *r, const Land &land);
bool add_forest(dai_renderer *r, const std::vector<Tree> &trees, Scene *scene);
bool add_mark(dai_renderer *r, const Sculpture &shapes, Scene *scene);
void light_mark(dai_renderer *r, const std::array<float, PIECES> &glow, Scene *scene);
// `around` is what stands there but the mark; sky and air have to be set.
bool photograph_around_mark(dai_renderer *r, const std::vector<dai_render_instance> &around);
bool add_boat(dai_renderer *r, dai_vec3 at, Scene *scene);
void set_dawn(dai_renderer *r, float seconds);      // sky, air and water

} // namespace lake

#endif
