// The Gosausee at dawn with the glass mark in it: everything lake_shot draws.
#ifndef DAI_LAKE_SCENE_HPP
#define DAI_LAKE_SCENE_HPP

#include "lake_data.hpp"
#include "dai_render.h"

#include <array>

namespace lake {

// Heights are above the water level of the scan, x to the right, -z towards the summit.
const float WATER_LEVEL = 0.3f;

struct Mark {
    std::array<dai_material, PIECES> core{}, block{};
    std::array<dai_texture, PIECES> map{};
    std::array<float, PIECES> map_strength{};
    std::array<dai_vec3, PIECES> middle{};
};

struct Scene {
    std::vector<dai_render_instance> instances;
    std::vector<dai_light> lights;
    Mark mark;
    size_t first_boat = 0;
};

struct Moment {
    float seconds = 0;                                  // of the film: water, mist and clouds move with it
    std::array<float, PIECES> glow{ { 1, 1, 1, 1 } };     // how bright each piece is lit
};

struct Camera {
    dai_vec3 eye{ 0, 7, 0 }, target{ 0, 7, -100 };
    float width_deg = 46;       // across the picture
    float shift_up = 0.47f;     // in half picture heights, see dai_render_lens_shift()
    float roll_deg = 0;
};

// false = the renderer refused something, see dai_render_last_error().
bool build(dai_renderer *r, const Data &data, dai_vec3 boat, Scene *out);
void set_moment(dai_renderer *r, const Moment &m, Scene *scene);
void set_camera(dai_renderer *r, const Camera &c, float aspect);

} // namespace lake

#endif
