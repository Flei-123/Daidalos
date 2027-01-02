// Nodes that let go of particles (docs/EFFECTS.md). They run with the ticks of the
// game, so a replay and every picture of a film see the same smoke, and share one
// particle system with game.burst().
#include "game_state.hpp"
#include "loading.hpp"
#include "effects/effect_shaders.hpp"

#include "dai_emitter_presets.h"

#include <algorithm>
#include <cstring>

namespace daigame {
namespace {

const uint32_t MAX_PARTICLES = 8192;
const float WARMUP_STEP = 1.0f / 30.0f;
const float LONGEST_WARMUP = 60.0f;

const struct { const char *name; int blend; } LOOKS[] = {
    { "smoke", DAI_BLEND_SMOKE }, { "flame", DAI_BLEND_FLAME }, { "spark", DAI_BLEND_ADD },
    { "flake", DAI_BLEND_FLAKE }, { "dot", DAI_BLEND_ALPHA },
};

int blend_of(const char *look) {
    for (const auto &l : LOOKS)
        if (!std::strcmp(l.name, look)) return l.blend;
    const int effect = effect_blend(look);
    return effect < 0 ? DAI_BLEND_ALPHA : effect;
}

int hit_world(void *, dai_vec3 from, dai_vec3 direction, float distance, dai_vec3 *point, dai_vec3 *normal) {
    dai_ray_hit hit{};
    if (!dai_raycast(state().world, from, direction, distance, &hit)) return 0;
    *point = hit.point;
    *normal = hit.normal;
    return 1;
}

dai_vec3 scaled(const dai_vec3 &v, float k) { return dai_vec3{ v.x * k, v.y * k, v.z * k }; }

dai_emitter_desc describe(dai_node node, const dai_node_desc &r) {
    dai_emitter_desc d = dai_emitter_desc_default();
    dai_vec3 scale{ 1, 1, 1 };
    dai_doc_world_transform(state().doc, node, &d.position, &d.turn, &scale);
    live_transform(node, &d.position, &d.turn);
    d.box = dai_vec3{ r.emitter_box.x * scale.x, r.emitter_box.y * scale.y, r.emitter_box.z * scale.z };
    d.blend = blend_of(r.emitter_look);
    const float glow = d.blend == DAI_BLEND_SMOKE || d.blend == DAI_BLEND_FLAKE ? 1.0f : r.emitter_glow;
    d.color_start = scaled(r.emitter_color_start, glow);
    d.color_end = scaled(r.emitter_color_end, glow);
    d.rate = r.emitter_rate;
    d.lifetime = r.emitter_life; d.lifetime_jitter = r.emitter_life_jitter;
    d.speed = r.emitter_speed; d.speed_jitter = r.emitter_speed_jitter;
    d.spread_deg = r.emitter_spread;
    d.gravity = r.emitter_gravity; d.drag = r.emitter_drag;
    const dai_vec3 storm = wind_at(d.position);
    d.wind = dai_vec3{ r.emitter_wind.x + storm.x, r.emitter_wind.y, r.emitter_wind.z + storm.z }; d.turbulence = r.emitter_turbulence; d.eddy_size = r.emitter_eddy;
    d.size_start = r.emitter_size_start; d.size_end = r.emitter_size_end;
    d.alpha_start = r.emitter_alpha_start; d.alpha_end = r.emitter_alpha_end;
    d.fade_in = r.emitter_fade_in;
    d.spin = r.emitter_spin; d.stretch = r.emitter_stretch; d.softness = r.emitter_softness;
    d.collides = r.emitter_collide; d.bounce = r.emitter_bounce;
    d.seed = (uint32_t)r.emitter_seed * 7919u + (uint32_t)node + state().options.seed;
    return d;
}

bool emits(const dai_node_desc &r) { return r.emitter && !r.disabled; }

// New ones begin switched off, so the next tick lets go of their burst.
void look_for_emitters() {
    State &g = state();
    g.emitters_seen_at = dai_doc_revision(g.doc);
    for (dai_node n : all_nodes(g.doc)) {
        const dai_node_desc *record = dai_doc_peek(g.doc, n);
        if (!record) continue;
        const dai_node_desc &r = *record;
        if (!emits(r)) continue;
        const auto known = [n](const WornEmitter &e) { return e.node == n; };
        if (std::any_of(g.emitters.begin(), g.emitters.end(), known)) continue;
        const dai_emitter_desc desc = describe(n, r);
        const dai_emitter made = dai_particles_add(particles(), &desc);
        dai_particles_enable(particles(), made, 0);
        g.emitters.push_back(WornEmitter{ n, made, false });
    }
}

// false: its node is gone.
bool follow(WornEmitter *e) {
    dai_node_desc r{};
    if (dai_doc_get(state().doc, e->node, &r) != DAI_OK) {
        dai_particles_remove(particles(), e->emitter);
        return false;
    }
    const bool on = emits(r), started = on && !e->on;
    e->on = on;
    dai_particles_enable(particles(), e->emitter, on);
    if (!on) return true;
    const dai_emitter_desc desc = describe(e->node, r);
    dai_particles_describe(particles(), e->emitter, &desc);
    if (started && r.emitter_burst > 0) dai_particles_burst(particles(), e->emitter, (uint32_t)r.emitter_burst);
    return true;
}

void follow_all() {
    std::vector<WornEmitter> &all = state().emitters;
    all.erase(std::remove_if(all.begin(), all.end(), [](WornEmitter &e) { return !follow(&e); }), all.end());
}

float longest_warmup() {
    float longest = 0;
    for (const WornEmitter &e : state().emitters) {
        dai_node_desc r{};
        if (dai_doc_get(state().doc, e.node, &r) == DAI_OK) longest = std::max(longest, r.emitter_warmup);
    }
    return std::min(longest, LONGEST_WARMUP);
}

// Those that need less time join in later, so all of them are there at the same moment.
void warm_up() {
    for (float left = longest_warmup(); left > 0; left -= WARMUP_STEP) {
        for (WornEmitter &e : state().emitters) {
            dai_node_desc r{};
            if (dai_doc_get(state().doc, e.node, &r) == DAI_OK && r.emitter_warmup >= left && !e.on) follow(&e);
        }
        dai_particles_update(particles(), WARMUP_STEP);
    }
}

}  // namespace

dai_particles *particles() {
    State &g = state();
    if (!g.particles) {
        g.particles = dai_particles_create(MAX_PARTICLES);
        dai_particles_obstacles(g.particles, hit_world, nullptr);
    }
    return g.particles;
}

bool switch_particles(bool on) {
    const bool before = state().feel.particles;
    state().feel.particles = on;
    return before;
}

void expect_emitters() {
    if (!state().renderer || !state().feel.particles) return;
    for (dai_node n : all_nodes(state().doc)) {
        const dai_node_desc *r = dai_doc_peek(state().doc, n);
        // also those still switched off: a shader or picture made at the first burst would stall it
        if (r && (r->emitter || r->emitter_look[0])) dai_render_particles_expect(state().renderer, blend_of(r->emitter_look));
    }
}

void start_emitters() {
    if (!state().feel.particles) return;
    look_for_emitters();
    particles();                // made here: the worker below only simulates
    load_beside(warm_up);
    loading_step();       // half a second and more of simulating
}

void update_emitters(double dt) {
    State &g = state();
    if (!g.feel.particles) return;
    // any edit may switch one on, and its burst belongs to this tick
    if (g.emitters_seen_at != dai_doc_revision(g.doc)) look_for_emitters();
    if (!g.emitters.empty()) follow_all();
    if (g.particles) dai_particles_update(g.particles, (float)dt);
}

void puff_dust(dai_node like, dai_vec3 at, float size, uint32_t count, uint32_t variety) {
    State &g = state();
    if (!g.feel.particles) return;
    dai_node_desc r{};
    // a template is usually switched off, so what counts is that it names a look
    if (like == DAI_INVALID_NODE || dai_doc_get(g.doc, like, &r) != DAI_OK || !r.emitter_look[0]) {
        r = dai_node_desc{};
        const float wide = std::max(size, 0.5f);
        dai_emitter_preset_apply(*dai_emitter_preset_named("dust"), { wide, wide * 0.5f, wide }, &r);
        r.emitter_burst = 4;
        r.emitter_alpha_start = 0.5f;
        like = DAI_INVALID_NODE;
    }
    dai_emitter_desc d = describe(like, r);
    d.turn = { 0, 0, 0, 1 };
    d.seed += variety * 2654435761u;
    dai_particles_burst_at(particles(), &d, at, count ? count : (uint32_t)std::max(r.emitter_burst, 1));
}

void release_emitters() {
    State &g = state();
    dai_particles_destroy(g.particles);
    g.particles = nullptr;
    g.emitters.clear();
    g.emitters_seen_at = 0;
    forget_effects();
}

void draw_particles(const Camera &camera, float alpha) {
    State &g = state();
    static std::vector<dai_particle> quads(MAX_PARTICLES);
    const uint32_t n = g.particles ? dai_particles_fill_at(g.particles, quads.data(), MAX_PARTICLES, camera.eye,
                                                           (float)since_tick(alpha)) : 0;
    dai_render_particles(g.renderer, quads.data(), n);
}

}  // namespace daigame
