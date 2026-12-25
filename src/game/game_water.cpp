// The water of the scene, moved by the time of the simulation: jumping to a
// moment shows the waves that playing up to it shows.
#include "game_state.hpp"
#include "staging.hpp"

#include <algorithm>

namespace daigame {
namespace {

// The renderer takes 0 metres as "not said"; a node that says 0 means at once.
const float NO_DEPTH = 1e-4f;

// Seconds from the last tick to the moment on screen; negative in a live game,
// which draws between the last two ticks.
double since_tick(float alpha) { return state().run.land.moment + (alpha - 1.0) * tick_seconds(); }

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

// The renderer wants one flow since second 0. A flow that changes on the way
// (a film track, a script) must not move what has already drifted, so it gets
// the mean of what there was.
void set_motion(const dai_node_desc &r, double late, dai_water_desc *out) {
    const LandRun &land = state().run.land;
    const double seconds = (double)dai_current_tick(state().world) * tick_seconds() + late;
    out->time = (float)seconds;
    out->flow = dai_vec2{ r.water_flow.x, r.water_flow.z };
    if (seconds <= 0) return;
    out->flow.x = (float)((land.drift_x + r.water_flow.x * late) / seconds);
    out->flow.y = (float)((land.drift_z + r.water_flow.z * late) / seconds);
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
    set_motion(r, since_tick(alpha), out);
    return true;
}

void apply_water(float alpha) {
    dai_water_desc water{};
    dai_render_water(state().renderer, water_now(&water, alpha) ? &water : nullptr);
}

void set_moment(double seconds) { state().run.land.moment = seconds; }

}  // namespace daigame
