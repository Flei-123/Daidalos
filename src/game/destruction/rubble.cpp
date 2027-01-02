#include "rubble.hpp"

#include "rubble_meshes.hpp"

#include "../game_state.hpp"
#include "../staging.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

using namespace daimath;

namespace daigame {
namespace {

const size_t MOST_BITS = 1400;
const float GRAVITY = 9.81f;
const float SINKS = 0.55f;          // of its size, how high above the floor a bit lies

float roll(RubbleRun &run) {        // 0..1, the same on every run
    run.dice = run.dice * 1664525u + 1013904223u;
    return (float)(run.dice >> 8) / 16777215.0f;
}

float spread_of(RubbleRun &run, float half) { return (roll(run) * 2 - 1) * half; }

float floor_under(dai_vec3 at) {
    float y = 0;
    if (ground_height(at.x, at.z, &y)) return y;
    dai_ray_hit hit{};
    // a level without terrain: whatever lies below carries it
    return dai_raycast(state().world, at, { 0, -1, 0 }, 200, &hit) ? hit.point.y : at.y - 200;
}

dai_mesh clod_mesh(uint32_t number) {
    State &g = state();
    if (!g.renderer) return DAI_MESH_BOX;
    dai_mesh &mesh = g.run.destruction.rubble.clods[number % CLOD_LOOKS];
    if (!mesh) mesh = daidestruct::clod(number % CLOD_LOOKS).upload(g.renderer);
    return mesh;
}

dai_quat turned(const RubbleBit &bit) {
    const float s = std::sin(bit.angle / 2);
    return { bit.axis.x * s, bit.axis.y * s, bit.axis.z * s, std::cos(bit.angle / 2) };
}

void add_bit(const Throw &t, float floor) {
    State &g = state();
    RubbleRun &run = g.run.destruction.rubble;
    RubbleBit bit;
    const dai_vec3 off{ spread_of(run, t.spread.x), spread_of(run, t.spread.y), spread_of(run, t.spread.z) };
    bit.position = sum(t.at, off);
    const float heading = roll(run) * 6.2831853f, fast = t.out * (0.25f + 0.75f * roll(run));
    bit.velocity = { std::cos(heading) * fast, t.up * (0.2f + 0.8f * roll(run)), std::sin(heading) * fast };
    bit.axis = unit({ spread_of(run, 1), spread_of(run, 1) + 0.01f, spread_of(run, 1) });
    bit.angle = roll(run) * 6.2831853f;
    bit.turn = spread_of(run, 9);
    // many small ones, few large: squaring the roll leans it that way
    const float big = roll(run);
    bit.size = t.size * (0.25f + 0.75f * big * big);
    bit.floor = floor + bit.size * SINKS;

    dai_entity_desc d = dai_entity_desc_default();
    d.body.shape = DAI_SHAPE_BOX;
    d.body.half_extent = { bit.size * (0.8f + 0.6f * roll(run)), bit.size * 0.6f, bit.size };
    d.body.position = bit.position;
    d.body.rotation = turned(bit);
    d.mesh = clod_mesh((uint32_t)run.bits.size());
    d.color = scaled(t.color, 0.7f + 0.4f * roll(run));
    d.roughness = 0.95f;
    bit.entity = dai_scene_spawn_render(g.scene, &d);
    if (bit.entity != DAI_INVALID_ENTITY) run.bits.push_back(bit);
}

}  // namespace

void throw_rubble(const Throw &t) {
    const float floor = floor_under(t.at);
    for (int i = 0; i < t.count && state().run.destruction.rubble.bits.size() < MOST_BITS; ++i) add_bit(t, floor);
}

void update_rubble(float dt) {
    State &g = state();
    for (RubbleBit &bit : g.run.destruction.rubble.bits) {
        if (bit.resting) continue;
        bit.velocity.y -= GRAVITY * dt;
        bit.position = sum(bit.position, scaled(bit.velocity, dt));
        bit.angle += bit.turn * dt;
        float ground = 0;
        // thrown onto a rim or down a hole, it lies where it arrives, not where it started
        if (ground_height(bit.position.x, bit.position.z, &ground)) bit.floor = ground + bit.size * SINKS;
        if (bit.position.y <= bit.floor) {
            bit.position.y = bit.floor;
            // one small hop, then it lies
            bit.resting = bit.velocity.y > -3;
            bit.velocity = { bit.velocity.x * 0.4f, -bit.velocity.y * 0.25f, bit.velocity.z * 0.4f };
            bit.turn *= 0.4f;
        }
        dai_scene_set_transform(g.scene, bit.entity, bit.position, turned(bit));
    }
}

dai_mesh cracked_mesh(int thin, uint32_t number) {
    State &g = state();
    if (!g.renderer) return 0;
    dai_mesh &mesh = g.run.destruction.rubble.slabs[thin][number % SLAB_LOOKS];
    if (!mesh) mesh = daidestruct::cracked_slab(thin, number % SLAB_LOOKS).upload(g.renderer);
    return mesh;
}

void release_rubble_meshes() {
    State &g = state();
    if (!g.renderer) return;
    RubbleRun &run = g.run.destruction.rubble;
    for (auto &axis : run.slabs)
        for (dai_mesh &mesh : axis)
            if (mesh) dai_render_mesh_destroy(g.renderer, mesh);
    for (dai_mesh &mesh : run.clods)
        if (mesh) dai_render_mesh_destroy(g.renderer, mesh);
    run = RubbleRun{};
}

}  // namespace daigame
