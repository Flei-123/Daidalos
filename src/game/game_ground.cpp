// The terrain as the renderer wants it.
#include "game_state.hpp"

#include "dai_alpine.h"

namespace daigame {
namespace {

// Without a material a layer still looks like what it is for.
const dai_terrain_layer PLAIN_LAYERS[DAI_TERRAIN_LAYERS] = {
    { { 0.085f, 0.105f, 0.048f }, 0, 5.0f, 0.95f },     // flat ground
    { { 0.230f, 0.200f, 0.175f }, 0, 6.0f, 0.90f },     // rock
    { { 0.250f, 0.215f, 0.150f }, 0, 3.0f, 0.85f },     // shore
    { { 0.130f, 0.125f, 0.055f }, 0, 4.0f, 0.95f },     // patches
};

void read_layers(const char *materials, dai_terrain_layer out[DAI_TERRAIN_LAYERS]) {
    std::string rest = materials;
    for (int i = 0; i < DAI_TERRAIN_LAYERS; ++i) {
        const size_t end = rest.find(';');
        const std::string name = rest.substr(0, end);
        out[i] = PLAIN_LAYERS[i];
        if (!name.empty() && !material_as_layer(name, &out[i])) log("terrain: no material '%s'", name.c_str());
        rest = end == std::string::npos ? "" : rest.substr(end + 1);
    }
}

std::string look_of(const dai_node_desc &r, const LandRun &land) {
    const dai_vec3 at = land.ground.node;
    char key[768];
    std::snprintf(key, sizeof(key), "%s|%g %g %g|%s|%g|%s|%g", state().ground.file.c_str(), at.x, at.y, at.z,
                  r.terrain_weights, r.terrain_detail, r.materials, land.has_shore ? land.shore : 0.0f);
    return key;
}

void show_ground(const dai_node_desc &r, const LandRun &land) {
    const dailand::Heights &map = *land.ground.map;
    std::vector<uint8_t> file, weights;
    std::string error;
    if (r.terrain_weights[0] && !(read_land_file(r.terrain_weights, &file, &error) &&
                                  dailand::read_weights(file.data(), file.size(), map.samples, &weights, &error)))
        log("terrain weights '%s': %s", r.terrain_weights, error.c_str());
    dai_terrain_desc d{};
    d.heights = map.values.data();
    d.samples = map.samples;
    d.spacing = map.spacing;
    d.origin = land.ground.origin();
    d.weights = weights.empty() ? nullptr : weights.data();
    read_layers(r.materials, d.layers);
    // Without water there is no shore, so its band lies below everything.
    d.shore_height = land.has_shore ? land.shore : d.origin.y + map.lowest - 100.0f;
    d.lod_distance = r.terrain_detail;
    if (dai_render_terrain(state().renderer, &d) != DAI_OK)
        log("terrain: %s", dai_render_last_error(state().renderer));
}

void show_rock(const dai_node_desc &r) {
    const dai_alpine_ground rock{ r.terrain_rock_light, r.terrain_rock_dark, r.terrain_snow, r.terrain_relief,
                                  r.terrain_snow_from, r.terrain_snow_full, r.terrain_low_snow, r.terrain_ledge };
    dai_render_alpine_ground(state().renderer, r.terrain_alpine ? &rock : nullptr);
}

}  // namespace

void apply_ground() {
    State &g = state();
    follow_ground();        // a film moves it between two ticks
    dai_node_desc r{};
    const LandRun &land = g.run.land;
    if (!land.ground.map || !land_record(land.terrain, &r)) {
        if (g.ground.drawn) dai_render_terrain(g.renderer, nullptr);
        g.ground.drawn = false;
        g.ground.shown.clear();
        return;
    }
    show_rock(r);
    const std::string look = look_of(r, land);
    if (g.ground.drawn && g.ground.shown == look) return;
    g.ground.drawn = true;
    g.ground.shown = look;
    show_ground(r, land);
}

}  // namespace daigame
