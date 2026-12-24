// Game feel: camera shake, hit stop and particle bursts. All of it counts in
// ticks, so a replay shows the same thing, and all of it can be switched off.
#include "game_state.hpp"

#include <cmath>
#include <cstring>

namespace daigame {
namespace {

const uint32_t MAX_PARTICLES = 4096;
const int MAX_FREEZE_TICKS = 30;

struct Burst {
    const char *name;
    uint32_t count;
    float speed, lifetime, gravity, size;
    dai_vec3 color;
    int blend;
};

const Burst BURSTS[] = {
    { "hit", 40, 4.0f, 0.35f, 0.6f, 0.14f, { 1.0f, 0.75f, 0.25f }, DAI_BLEND_ADD },
    { "dust", 24, 1.4f, 0.7f, 0.15f, 0.30f, { 0.55f, 0.50f, 0.42f }, DAI_BLEND_ALPHA },
    { "sparkle", 60, 2.5f, 0.9f, -0.1f, 0.10f, { 0.45f, 0.90f, 1.0f }, DAI_BLEND_ADD },
    { "explosion", 140, 7.0f, 0.8f, 0.4f, 0.45f, { 1.0f, 0.45f, 0.08f }, DAI_BLEND_ADD },
};

const Burst *burst_named(const char *name) {
    for (const Burst &b : BURSTS)
        if (std::strcmp(b.name, name) == 0) return &b;
    return nullptr;
}

dai_emitter_desc emitter_of(const Burst &b) {
    dai_emitter_desc d = dai_emitter_desc_default();
    d.spread_deg = 180.0f;
    d.speed = b.speed;
    d.speed_jitter = 0.5f;
    d.lifetime = b.lifetime;
    d.lifetime_jitter = 0.4f;
    d.gravity = b.gravity;
    d.drag = 1.5f;
    d.size_start = b.size;
    d.size_end = b.size * 0.2f;
    d.color_start = d.color_end = b.color;
    d.alpha_start = 0.95f;
    d.alpha_end = 0.0f;
    d.blend = b.blend;
    d.seed = state().options.seed + (uint32_t)dai_current_tick(state().world);
    return d;
}

// -1..1, a function of the tick: the same shake in every replay.
float noise(uint64_t tick, int axis) {
    uint32_t x = (uint32_t)tick * 2654435761u + (uint32_t)axis * 374761393u;
    x ^= x >> 13;
    x *= 1274126177u;
    x ^= x >> 16;
    return (float)(x & 0xFFFF) / 32767.5f - 1.0f;
}

}  // namespace

void parse_feel(const std::string &text) {
    Feel &feel = state().feel;
    feel = Feel();
    if (text == "off") feel = Feel{ false, false, false, false };
    if (text.find("shake=off") != std::string::npos) feel.shake = false;
    if (text.find("hitstop=off") != std::string::npos) feel.hitstop = false;
    if (text.find("particles=off") != std::string::npos) feel.particles = false;
    if (text.find("sound=off") != std::string::npos) feel.sound = false;
}

void game_shake(double strength, int ticks) {
    if (!state().feel.shake || strength <= 0 || ticks <= 0) return;
    state().run.shake = Shake{ (float)strength, ticks, ticks };
}

void game_freeze(int ticks) {
    if (!state().feel.hitstop || ticks <= 0) return;
    state().run.freeze = ticks < MAX_FREEZE_TICKS ? ticks : MAX_FREEZE_TICKS;
}

void game_burst(const char *preset, dai_vec3 position) {
    State &g = state();
    const Burst *burst = burst_named(preset);
    if (!burst) { record_script_error("game.burst", "frame", std::string("unknown preset ") + preset); return; }
    if (!g.feel.particles) return;
    if (!g.particles) g.particles = dai_particles_create(MAX_PARTICLES);
    const dai_emitter_desc desc = emitter_of(*burst);
    dai_particles_burst_at(g.particles, &desc, position, burst->count);
}

bool consume_freeze() {
    State &g = state();
    if (g.run.freeze <= 0) return false;
    --g.run.freeze;
    return true;
}

void advance_feel(double dt) {
    State &g = state();
    if (g.run.shake.left > 0) --g.run.shake.left;
    if (g.particles) dai_particles_update(g.particles, (float)dt);
}

dai_vec3 shake_offset() {
    const Shake &s = state().run.shake;
    if (s.left <= 0) return dai_vec3{ 0, 0, 0 };
    const float amount = s.strength * (float)s.left / (float)s.ticks;
    const uint64_t tick = dai_current_tick(state().world);
    return dai_vec3{ noise(tick, 0) * amount, noise(tick, 1) * amount, noise(tick, 2) * amount * 0.5f };
}

void draw_particles(const Camera &camera) {
    State &g = state();
    static std::vector<dai_particle> quads(MAX_PARTICLES);
    const uint32_t n = g.particles
        ? dai_particles_fill(g.particles, quads.data(), MAX_PARTICLES, camera.eye) : 0;
    dai_render_particles(g.renderer, quads.data(), n);
}

}  // namespace daigame
