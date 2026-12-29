// Nodes with float.enabled: loose bodies are pushed, everything else is carried
// by pose, so that riders go with it (ride/).
#include "game_state.hpp"
#include "staging.hpp"

#include "dai_query.h"

#include <cmath>

namespace daigame {
namespace {

const float GRAVITY = 9.81f;

daifloat::Hull hull_of(const dai_node_desc &r, dai_vec3 half_extent) {
    return { half_extent, r.float_buoyancy, r.float_damping, r.float_draft };
}

// A loose barrel or crate: the water lifts it and it still hits things.
void push(const daifloat::Hull &hull, dai_body body, const daifloat::Water &water, float dt) {
    State &g = state();
    dai_transform t{};
    daifloat::Level level;
    if (dai_body_get(g.world, body, &t) != DAI_OK ||
        !daifloat::water_level(water, hull, t.position, { 0, 0, 0, 1 }, &level)) return;
    const float depth = level.height - t.position.y;
    if (depth < -hull.half_extent.y) return;        // clear of the water
    dai_vec3 v{}, w{};
    dai_body_get_velocity(g.world, body, &v, &w);
    const float drag = hull.damping * dt;
    v = { v.x * (1 - drag), v.y + (hull.buoyancy * depth - hull.damping * v.y + GRAVITY) * dt,
          v.z * (1 - drag) };
    w = { w.x * (1 - drag), w.y * (1 - drag), w.z * (1 - drag) };
    dai_body_set_velocity(g.world, body, v, w);
}

void carry_on_water(dai_node n, const daifloat::Hull &hull, const daifloat::Water &water, float dt) {
    State &g = state();
    auto found = g.run.floating.find(n);
    if (found == g.run.floating.end()) {
        daifloat::Floating fresh;
        if (!live_transform(n, &fresh.position, &fresh.heading)) return;
        found = g.run.floating.emplace(n, fresh).first;
    }
    daifloat::Floating &it = found->second;
    // Scripts and films steer the hull across the water; how it rides up and down is the water's.
    dai_vec3 now{};
    dai_quat turned{};
    if (live_transform(n, &now, &turned)) {
        it.position.x = now.x;
        it.position.z = now.z;
    }
    dai_quat rotation{};
    daifloat::advance(it, hull, water, dt, &rotation);
    live_set_transform(n, &it.position, &rotation);
}

}  // namespace

void update_floats(double dt) {
    State &g = state();
    float height = 0;
    // which water a body belongs to depends on how high it is: a room or the sea
    const daifloat::Water water = [&height](float x, float z, float *y) { return water_surface_at({ x, height, z }, y); };
    for (dai_node n : all_nodes(g.doc)) {
        const dai_node_desc *r = dai_doc_peek(g.doc, n);
        if (!r || !r->float_enabled) continue;
        const dai_entity entity = dai_doc_sync_entity(g.sync, n);
        const dai_body body = entity ? dai_scene_body(g.scene, entity) : 0;
        dai_body_info info{};
        if (!body || !dai_body_get_info(g.world, body, &info)) continue;
        const daifloat::Hull hull = hull_of(*r, info.half_extent);
        dai_vec3 at{};
        if (!live_transform(n, &at, nullptr)) continue;
        height = at.y;
        if (info.motion == DAI_DYNAMIC) push(hull, body, water, (float)dt);
        else carry_on_water(n, hull, water, (float)dt);
    }
}

}  // namespace daigame
