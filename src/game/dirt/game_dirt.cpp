// Dirty ground (docs/DIRT.md): at most one draw per layer, laid once on what is
// solid below the node. Wetness of the weather (env.wet) shines on it like on all else.
#include "../game_state.hpp"

#include "dirt_layout.hpp"

#include <algorithm>

namespace daigame {
namespace {

static_assert(DIRT_LAYERS <= WornMeshes::PARTS, "too many layers");

const float PROBE_ABOVE = 1.5f, PROBE_DEPTH = 40.0f;

// colour, roughness; puddles mirror, the rest is matt
const struct { dai_vec3 color; float roughness; } LOOKS[DIRT_LAYERS] = {
    { { 0.055f, 0.038f, 0.024f }, 0.55f },  // mud
    { { 0.020f, 0.018f, 0.016f }, 0.04f },  // puddle
    { { 0.028f, 0.022f, 0.018f }, 0.35f },  // tracks
    { { 0.68f, 0.58f, 0.42f }, 0.85f },     // paper
    { { 0.07f, 0.045f, 0.025f }, 0.9f },    // twigs and clods
    { { 0.55f, 0.56f, 0.60f }, 0.95f },     // dirty snow
};

DirtSpec spec_of(const dai_node_desc &r) {
    DirtSpec s;
    s.points = r.dirt_points;
    s.area_x = r.dirt_size.x;
    s.area_z = r.dirt_size.z;
    s.width = r.dirt_width;
    s.mud = r.dirt_mud;
    s.puddles = r.dirt_puddles;
    s.ruts = r.dirt_ruts;
    s.snow = r.dirt_snow;
    s.litter = r.dirt_litter;
    s.seed = (uint32_t)r.dirt_seed;
    return s;
}

std::string key_of(const dai_node_desc &r, const WornMeshes &placed) {
    char key[256];
    std::snprintf(key, sizeof(key), "%g %g %g|%g %g %g %g|%g %g %g %g %g|%g %g %d|", placed.position.x,
                  placed.position.y, placed.position.z, placed.rotation.x, placed.rotation.y, placed.rotation.z,
                  placed.rotation.w, r.dirt_width, r.dirt_mud, r.dirt_puddles, r.dirt_ruts, r.dirt_snow,
                  r.dirt_litter, r.dirt_size.x * 1000 + r.dirt_size.z, r.dirt_seed);
    return std::string(key) + r.dirt_points;
}

// The ground below a point of the node, in the node's space.
float height_below(const WornMeshes &worn, float x, float z) {
    const dai_vec3 local = rotate(worn.rotation, { x, 0, z });
    const dai_vec3 from{ worn.position.x + local.x, worn.position.y + PROBE_ABOVE, worn.position.z + local.z };
    dai_ray_hit hit{};
    if (!dai_raycast(state().world, from, { 0, -1, 0 }, PROBE_DEPTH, &hit)) return 0;
    return hit.point.y - worn.position.y;
}

void build(const dai_node_desc &r, WornMeshes *worn) {
    const DirtMeshes meshes = lay_dirt(spec_of(r), [worn](float x, float z) { return height_below(*worn, x, z); });
    dai_renderer *renderer = state().renderer;
    for (int i = 0; i < DIRT_LAYERS; ++i) {
        worn->meshes[i] = meshes.layers[i].upload(renderer);
        if (!worn->meshes[i]) continue;
        dai_material_desc look = dai_material_desc_default();
        look.base_color = LOOKS[i].color;
        look.roughness = LOOKS[i].roughness;
        worn->wear(renderer, i, look);
    }
}

}  // namespace

void apply_dirt(const std::vector<dai_node> &nodes) {
    State &g = state();
    std::vector<WornMeshes> kept;
    for (dai_node node : nodes) {
        const dai_node_desc *record = dai_doc_peek(g.doc, node);
        if (!record || !record->dirt || record->disabled) continue;
        const dai_node_desc &r = *record;
        WornMeshes placed;
        place_worn(node, &placed);
        bool made = false;
        kept.push_back(take_worn(g.dirty_grounds, node, key_of(r, placed), &made));
        WornMeshes &worn = kept.back();
        worn.position = placed.position;
        worn.rotation = placed.rotation;
        if (made) build(r, &worn);
    }
    g.dirty_grounds.swap(kept);
    for (WornMeshes &gone : kept) gone.release(g.renderer);
}

}  // namespace daigame
