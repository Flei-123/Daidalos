#include "lake_parts.hpp"

#include "dai_alpine.h"

#include <cmath>
#include <random>

namespace lake {
namespace {

const float PI = 3.14159265f;
const float NEAR_PLANE = 1, FAR_PLANE = 16000, SHADOW_REACH = 3500;
const int SPRUCE_KINDS = 6;
const float NEEDLE_WIDTH = 0.8f, NEEDLE_WIDTH_SPREAD = 0.35f;

const dai_vec3 FILL{ 0.060f, 0.100f, 0.200f }, MOONLIGHT{ 0.552f, 0.687f, 1.0f };

} // namespace

dai_mesh upload(dai_renderer *r, const std::vector<Geometry> &levels, const std::vector<float> &screens) {
    std::vector<dai_mesh_lod_level> out;
    for (size_t i = 0; i < levels.size(); ++i) {
        const Geometry &g = levels[i];
        out.push_back({ g.verts.data(), (uint32_t)g.verts.size(), g.idx.data(), (uint32_t)g.idx.size(),
                        i ? screens[i - 1] : 0.0f });
    }
    return dai_render_mesh_create_lods(r, out.data(), (uint32_t)out.size());
}

bool add_land(dai_renderer *r, const Land &land) {
    dai_terrain_desc d = {};
    d.heights = land.heights.data();
    d.samples = land.samples;
    d.spacing = land.spacing;
    d.origin = { land.min_x, 0, land.max_z - (land.samples - 1) * land.spacing };
    d.shore_height = WATER_LEVEL;
    d.lod_distance = 500;
    const dai_vec3 snow{ 0.84f, 0.88f, 0.95f }, rock{ 0.14f, 0.14f, 0.15f };
    d.layers[0].color = snow; d.layers[1].color = rock; d.layers[2].color = snow; d.layers[3].color = snow;
    dai_alpine_ground ground = {};
    ground.low_snow = 0.35f;
    dai_render_alpine_ground(r, &ground);
    return dai_render_terrain(r, &d) == DAI_OK;
}

bool add_forest(dai_renderer *r, const std::vector<Tree> &trees, Scene *scene) {
    // u of a twig is its snow: dark needles for most of them, white for the rest
    const uint8_t needles[4 * 4] = { 20, 36, 30, 255, 20, 36, 30, 255, 34, 50, 46, 255, 120, 136, 150, 255 };
    dai_material_desc skin = dai_material_desc_default();
    skin.base_color_tex = dai_render_texture_create(r, needles, 4, 1, DAI_TEXTURE_PICTURE);
    const dai_material material = dai_render_material_create(r, &skin);
    dai_mesh kinds[SPRUCE_KINDS];
    for (int k = 0; k < SPRUCE_KINDS; ++k) {
        std::vector<Geometry> levels;
        for (int l = 0; l < SPRUCE_LEVELS; ++l) levels.push_back(spruce(k, l));
        kinds[k] = upload(r, levels, { 0.16f, 0.06f });
        if (!kinds[k]) return false;
    }
    std::mt19937 dice(5);
    for (const Tree &t : trees) {
        const float turn = (float)(dice() % 6283) / 1000, wide = NEEDLE_WIDTH + NEEDLE_WIDTH_SPREAD * (float)(dice() % 100) / 100;
        dai_render_instance in = dai_render_instance_default();
        in.mesh = kinds[dice() % SPRUCE_KINDS];
        in.material = material;
        in.position = { t.x, t.ground - 0.4f, t.z };
        in.scale = { t.height * wide, t.height, t.height * wide };
        in.rotation = { 0, std::sin(turn / 2), 0, std::cos(turn / 2) };
        scene->instances.push_back(in);
    }
    return true;
}

bool build(dai_renderer *r, const Data &data, dai_vec3 boat, Scene *out) {
    dai_render_sun(r, { -0.511f, 0.454f, 0.730f }, MOONLIGHT, 0.35f / PI);
    dai_render_ambient(r, FILL, { FILL.x * 0.4f, FILL.y * 0.4f, FILL.z * 0.4f }, 1.0f);
    dai_render_shadow_extent(r, SHADOW_REACH);
    if (!add_land(r, data.land) || !add_forest(r, data.trees, out)) return false;
    set_dawn(r, 0);
    return photograph_around_mark(r, out->instances) && add_mark(r, data.sculpture, out) && add_boat(r, boat, out);
}

void set_moment(dai_renderer *r, const Moment &m, Scene *scene) {
    light_mark(r, m.glow, scene);
    set_dawn(r, m.seconds);
}

void set_camera(dai_renderer *r, const Camera &c, float aspect) {
    const float up_deg = 2 * std::atan(std::tan(c.width_deg * PI / 360) / aspect) * 180 / PI;
    const float roll = c.roll_deg * PI / 180;
    const float x = c.target.x - c.eye.x, z = c.target.z - c.eye.z, flat = std::sqrt(x * x + z * z);
    const dai_vec3 up{ -z / flat * std::sin(roll), std::cos(roll), x / flat * std::sin(roll) };
    dai_render_camera(r, c.eye, c.target, up, up_deg, NEAR_PLANE, FAR_PLANE);
    dai_render_lens_shift(r, 0, c.shift_up);
}

} // namespace lake
