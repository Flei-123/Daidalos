// Slime nodes (docs/SLIME.md): a column in a pipe or tank, or runs on a wall. The shape is
// made anew for every picture out of the node's properties and the time of the game.
#include "../game_state.hpp"
#include "slime_shape.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace daigame {
namespace {

float share(float v) { return std::min(std::max(v, 0.0f), 1.0f); }

SlimeSpec spec_of(const dai_node_desc &r, double moment) {
    SlimeSpec s;
    s.width = std::max(r.slime_size.x, 0.02f);
    s.height = std::max(r.slime_size.y, 0.02f);
    s.depth = r.slime_size.z > 0 ? r.slime_size.z : s.depth;
    s.level = share(r.slime_level);
    s.travel = r.slime_travel + (float)(r.slime_speed * moment);
    s.seconds = (float)moment;
    s.thickness = share(r.slime_thickness);
    s.bubbles = share(r.slime_bubbles);
    s.strands = share(r.slime_strands);
    s.fall = std::max(r.slime_fall, 0.0f);
    s.seed = (uint32_t)r.slime_seed;
    return s;
}

bool on_wall(const dai_node_desc &r) { return !std::strcmp(r.slime_shape, "wall"); }

// Metres of mass that light crosses.
float across(const dai_node_desc &r) {
    const SlimeSpec s = spec_of(r, 0);
    return on_wall(r) ? s.depth : s.width;
}

// The colour of glass is that of GLASS_TINT metres of it, that of a slime what is left of
// white light behind all of it: the same honey in a jar and in a tank.
dai_vec3 tint_of(const dai_node_desc &r) {
    const float GLASS_TINT = 0.01f, power = GLASS_TINT / across(r);
    const auto part = [&](float v) { return std::pow(std::min(std::max(v, 1e-3f), 1.0f), power); };
    return { part(r.slime_color.x), part(r.slime_color.y), part(r.slime_color.z) };
}

std::string look_of(const dai_node_desc &r) {
    char key[160];
    std::snprintf(key, sizeof(key), "%g %g %g %g %g %g %g %g %g", r.slime_color.x, r.slime_color.y, r.slime_color.z, r.slime_roughness,
                  r.slime_glow.x, r.slime_glow.y, r.slime_glow.z, share(r.slime_transparency), across(r));
    return key;
}

void dress(const dai_node_desc &r, WornMeshes *worn) {
    dai_material_desc look = dai_material_desc_default();
    look.base_color = r.slime_color;
    look.roughness = std::min(std::max(r.slime_roughness, 0.045f), 1.0f);
    look.emissive = r.slime_glow;
    look.transparency = share(r.slime_transparency);
    if (look.transparency > 0) {
        look.base_color = tint_of(r);
        look.thickness = across(r);
    } else look.slime = 1;
    worn->wear(state().renderer, 0, look);
}

void shape(const dai_node_desc &r, const SlimeSpec &spec, WornMeshes *worn) {
    const std::string made_of((on_wall(r) ? "w" : "p") + std::string((const char *)&spec, sizeof(spec)));
    if (made_of == worn->content) return;
    worn->content = made_of;
    if (worn->meshes[0]) dai_render_mesh_destroy(state().renderer, worn->meshes[0]);
    worn->meshes[0] = (on_wall(r) ? slime_on_wall(spec) : slime_in_pipe(spec)).upload(state().renderer);
}

// The time a shape is made for. Far away it is made anew less often than there are pictures:
// nobody sees a mass creep by a millimetre, and each shape costs as much as a hundred lamps.
double shaped_at(dai_node node, const dai_node_desc &r, const WornMeshes &worn, const dai_vec3 &eye, double moment) {
    const float SIZES_NEAR = 3, SECONDS_PER_SIZE = 0.012f, LONGEST = 0.5f;
    const dai_vec3 way{ worn.position.x - eye.x, worn.position.y - eye.y, worn.position.z - eye.z };
    const float away = std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z) / std::max({ r.slime_size.x, r.slime_size.y, 0.1f });
    const double wait = std::min((away - SIZES_NEAR) * SECONDS_PER_SIZE, LONGEST);
    if (wait <= 0) return moment;
    const double turn = std::fmod(node * 0.618, 1.0);       // not all of them in the same picture
    return std::max((std::floor(moment / wait + turn) - turn) * wait, 0.0);
}

}  // namespace

void apply_slime(const std::vector<dai_node> &nodes, double moment, const dai_vec3 &eye) {
    State &g = state();
    std::vector<WornMeshes> kept;
    for (dai_node node : nodes) {
        const dai_node_desc *record = dai_doc_peek(g.doc, node);
        if (!record || !record->slime || record->disabled) continue;
        const dai_node_desc &r = *record;
        bool made = false;
        kept.push_back(take_worn(g.slimes, node, look_of(r), &made));
        WornMeshes &worn = kept.back();
        place_worn(node, &worn);
        if (made) dress(r, &worn);
        shape(r, spec_of(r, shaped_at(node, r, worn, eye, moment)), &worn);
    }
    g.slimes.swap(kept);
    for (WornMeshes &gone : kept) gone.release(g.renderer);
}

}  // namespace daigame
