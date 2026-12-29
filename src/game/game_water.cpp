// The water of the scene, moved by the time of the simulation: jumping to a
// moment shows the waves that playing up to it shows.
#include "game_state.hpp"
#include "staging.hpp"
#include "sea/sea.hpp"

#include <algorithm>

namespace daigame {
namespace {

// The renderer takes 0 metres as "not said"; a node that says 0 means at once.
const float NO_DEPTH = 1e-4f;

void set_extent(const dai_node_desc &r, dai_vec3 middle, dai_water_desc *out) {
    dai_vec3 size = r.water_size;
    const dailand::Ground &ground = state().run.land.ground;
    if ((size.x <= 0 || size.z <= 0) && ground.map) {
        size = dai_vec3{ ground.map->size(), 0, ground.map->size() };
        middle = ground.node;
    }
    out->min_x = middle.x - size.x * 0.5f;
    out->max_x = middle.x + size.x * 0.5f;
    out->min_z = middle.z - size.z * 0.5f;
    out->max_z = middle.z + size.z * 0.5f;
}

void set_motion(const dai_node_desc &r, double late, dai_water_desc *out) {
    const double seconds = land_seconds(late);
    out->time = (float)seconds;
    out->flow = state().run.land.waves.mean(r.water_flow, late, seconds);
}

}  // namespace

bool water_now(dai_water_desc *out, float alpha) {
    dai_node_desc r{};
    dai_vec3 at{};
    const dai_node node = state().run.land.water;
    if (!land_record(node, &r) || !r.water || !live_transform(node, &at, nullptr)) return false;
    *out = dai_water_desc{};
    out->level = at.y;
    set_extent(r, at, out);
    out->shallow_color = r.water_color;
    out->deep_color = r.water_deep_color;
    out->deep_at = std::max(r.water_deep_at, NO_DEPTH);
    out->shore_fade = std::max(r.water_shore_fade, NO_DEPTH);
    out->ripple_size = r.water_wave_size;
    out->ripple_strength = r.water_wave_strength;
    out->gusts = r.water_gusts;
    set_motion(r, since_tick(alpha), out);
    return true;
}

void apply_water(float alpha) {
    dai_water_desc water{};
    const dai_water_desc *shown = water_now(&water, alpha) ? &water : nullptr;
    dai_render_water(state().renderer, shown);
    apply_sea(shown, alpha);
    apply_underwater();
    show_wet_spots();
}

void set_moment(double seconds) { state().run.land.moment = seconds; }

}  // namespace daigame
