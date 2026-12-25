// The mark: four blocks of clear glass, each around a softly glowing core, and the
// lamps that carry its light into the valley.

#include "lake_parts.hpp"

#include "dai_glow.h"
#include "dai_reflection_probes.h"

#include <cmath>

namespace lake {
namespace {

const float HEIGHT = 66, AWAY = 400, SUNK = 1.5f, YAW = 14 * 3.14159265f / 180;
// In heights of the mark.
const float DEPTH = 0.15f, WALL = 0.0085f, BLOCK_BEVEL = 0.0065f, CORE_BEVEL = 0.003f, LAMP_SIZE = 0.3f;
const float EDGE_REACH = 0.030f, SHEET = 0.016f;
const uint32_t MAP_SIZE = 1024;

const std::array<dai_vec3, PIECES> COLOR{ { { 0.0f, 0.362f, 0.745f }, { 0.0f, 0.122f, 0.515f },
                                           { 0.0056f, 0.440f, 0.565f }, { 0.0056f, 0.440f, 0.565f } } };
const std::array<dai_vec3, PIECES> EDGE{ { { 0.061f, 0.578f, 1.0f }, { 0.0f, 0.305f, 0.828f },
                                          { 0.080f, 0.807f, 0.807f }, { 0.080f, 0.807f, 0.807f } } };
const float CORE_GLOW = 1.1f, RIM_GLOW = 0.9f;
// The mist would stay dark at an exposure that shows the glass.
const float FRONT_BOOST = 28, BACK_BOOST = 91, LAMP_RANGE = 1500;

dai_vec3 scaled(dai_vec3 c, float k) { return { c.x * k, c.y * k, c.z * k }; }

dai_vec3 middle(const std::vector<dai_vec2> &outline) {
    dai_vec3 sum{ 0, 0, 0 };
    for (dai_vec2 p : outline) { sum.x += p.x; sum.y += p.y; }
    return scaled(sum, HEIGHT / (float)outline.size());
}

dai_vec3 placed(dai_vec3 p) {
    const float c = std::cos(YAW), s = std::sin(YAW);
    return { p.x * c + p.z * s, p.y + HEIGHT / 2 - SUNK, -p.x * s + p.z * c - AWAY };
}

dai_material_desc core_look(const Mark &mark, int piece, float glow) {
    dai_material_desc d = dai_material_desc_default();
    const float strength = mark.map_strength[piece] * CORE_GLOW * glow;
    d.base_color = { 0, 0, 0 };
    d.roughness = 0.6f;
    d.emissive = { strength, strength, strength };
    d.emissive_tex = mark.map[piece];
    return d;
}

dai_material_desc block_look(int piece, float glow) {
    dai_material_desc d = dai_material_desc_default();
    d.base_color = { 0, 0, 0 };
    d.roughness = 0.05f;
    d.transparency = 0.999f;
    d.emissive = scaled(EDGE[piece], RIM_GLOW * glow);
    d.emissive_rim = 1;
    return d;
}

bool paint_core(dai_renderer *r, const Sculpture &shapes, int piece, Mark *mark) {
    std::vector<uint8_t> px((size_t)MAP_SIZE * MAP_SIZE * 4);
    const dai_glow_look look{ COLOR[piece], EDGE[piece], EDGE_REACH, SHEET };
    const std::vector<dai_vec2> &outline = shapes.core[piece];
    mark->map_strength[piece] = dai_glow_map(outline.data(), (uint32_t)outline.size(), shapes.extent, &look, MAP_SIZE, px.data());
    mark->map[piece] = dai_render_texture_create(r, px.data(), MAP_SIZE, MAP_SIZE, DAI_TEXTURE_COLOR_MAP);
    return mark->map[piece] != 0;
}

bool add_solid(dai_renderer *r, const std::vector<dai_vec2> &outline, float depth, float bevel, float extent,
               dai_material material, Scene *scene) {
    std::vector<dai_vec2> full;
    for (dai_vec2 p : outline) full.push_back({ p.x * HEIGHT, p.y * HEIGHT });
    dai_render_instance in = dai_render_instance_default();
    in.mesh = upload(r, { rounded_block(full, depth * HEIGHT, bevel * HEIGHT, extent * HEIGHT) }, {});
    in.position = placed({ 0, 0, 0 });
    in.rotation = { 0, std::sin(YAW / 2), 0, std::cos(YAW / 2) };
    in.material = material;
    in.flags |= DAI_RI_NO_SHADOW;
    if (!in.mesh) return false;
    scene->instances.push_back(in);
    return true;
}

void light_valley(const Mark &mark, int piece, float glow, dai_light *lamps) {
    dai_glow_plate p = {};
    p.center = placed(mark.middle[piece]);
    p.front = { std::sin(YAW), 0, std::cos(YAW) };
    p.right = { std::cos(YAW), 0, -std::sin(YAW) };
    p.depth = DEPTH * HEIGHT;
    p.size = LAMP_SIZE * HEIGHT;
    p.color = EDGE[piece];
    p.glow = CORE_GLOW * glow;
    p.front_boost = FRONT_BOOST;
    p.back_boost = BACK_BOOST;
    p.range = LAMP_RANGE;
    dai_glow_lamps(&p, lamps);
}

} // namespace

bool add_mark(dai_renderer *r, const Sculpture &shapes, Scene *scene) {
    Mark &mark = scene->mark;
    scene->lights.resize(2 * PIECES);
    for (int i = 0; i < PIECES; ++i) {
        if (!paint_core(r, shapes, i, &mark)) return false;
        mark.middle[i] = middle(shapes.core[i]);
        const dai_material_desc core = core_look(mark, i, 1), block = block_look(i, 1);
        mark.core[i] = dai_render_material_create(r, &core);
        mark.block[i] = dai_render_material_create(r, &block);
        if (!add_solid(r, shapes.core[i], DEPTH - 2 * WALL, CORE_BEVEL, shapes.extent, mark.core[i], scene) ||
            !add_solid(r, shapes.block[i], DEPTH, BLOCK_BEVEL, shapes.extent, mark.block[i], scene)) return false;
    }
    return true;
}

// The dark sides of the glass mirror the valley, which hides most of the bright sky.
bool photograph_around_mark(dai_renderer *r, const std::vector<dai_render_instance> &around) {
    dai_reflection_probe p = {};
    p.center = { 0, HEIGHT * 0.6f, -AWAY + HEIGHT };
    p.rotation = { 0, 0, 0, 1 };
    p.size = { 1000, 400, 1000 };
    return dai_render_reflection_probes(r, &p, 1, around.data(), (uint32_t)around.size()) == DAI_OK;
}

void light_mark(dai_renderer *r, const std::array<float, PIECES> &glow, Scene *scene) {
    for (int i = 0; i < PIECES; ++i) {
        const dai_material_desc core = core_look(scene->mark, i, glow[i]), block = block_look(i, glow[i]);
        dai_render_material_update(r, scene->mark.core[i], &core);
        dai_render_material_update(r, scene->mark.block[i], &block);
        light_valley(scene->mark, i, glow[i], &scene->lights[2 * i]);
    }
}

} // namespace lake
