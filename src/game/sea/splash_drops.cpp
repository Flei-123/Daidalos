#include "splash.hpp"

#include "sea.hpp"
#include "storm.hpp"

#include "../game_state.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const dai_vec3 WATER_WHITE = { 0.60f, 0.65f, 0.68f };
const float THROWN = 4.0f;              // a wall throws water up faster than it came
const float FASTEST = 19;               // metres per second
const float MOST_DROPS = 220, MOST_PUFFS = 150;     // of one splash; all share the pool of the scene

const int TRIES = 5;                    // places looked at per tick for a crest
const float NEAREST = 6, FARTHEST = 75; // metres from the eye
const float BEGINS = 0.35f;             // strength of the storm
const float CREST = 0.3f;               // wave heights above the level

dai_emitter_desc water_look(int blend, uint32_t seed) {
    dai_emitter_desc d = dai_emitter_desc_default();
    d.blend = blend;
    d.color_start = d.color_end = WATER_WHITE;
    d.speed_jitter = 0.9f;
    d.lifetime_jitter = 0.5f;
    d.softness = 0.4f;
    d.seed = seed * 2654435761u + state().options.seed;
    return d;
}

// Along the wall, thrown up it and a little away.
void stand_at_wall(const Splash &s, float speed, dai_emitter_desc *d) {
    d->direction = dai_vec3{ s.out.x * 0.35f, 1, s.out.z * 0.35f };
    d->spread_deg = 20;
    d->speed = speed;
    // square, as the box does not know which way the wall runs
    const float side = std::max(0.4f, s.wide * 0.7f);
    d->box = dai_vec3{ side * std::fabs(s.out.z) + 0.4f, 0.3f, side * std::fabs(s.out.x) + 0.4f };
    d->wind = wind_at(dai_vec3{ s.at.x + s.out.x, s.at.y + 0.5f, s.at.z + s.out.z });
}

void throw_heavy(const Splash &s, float speed, uint32_t count, uint32_t seed) {
    dai_emitter_desc d = water_look(DAI_BLEND_FLAKE, seed);
    stand_at_wall(s, speed, &d);
    d.lifetime = 1.9f;
    d.gravity = 1;
    d.drag = 0.35f;
    d.size_start = 0.075f;
    d.size_end = 0.03f;
    d.alpha_start = 0.8f;
    d.alpha_end = 0.4f;
    d.stretch = 0.035f;
    dai_particles_burst_at(particles(), &d, s.at, count);
}

// Drops too fine to be seen one by one: many faint soft dots, drawn out along their way.
// A puff of smoke has an edge, and next to a lamp it would be seen as a ball.
void throw_mist(const Splash &s, float speed, uint32_t count, uint32_t seed) {
    dai_emitter_desc d = water_look(DAI_BLEND_FLAKE, seed);
    stand_at_wall(s, speed * 0.85f, &d);
    d.lifetime = 1.15f;
    d.gravity = 0.7f;
    d.drag = 0.8f;
    d.size_start = 0.22f + 0.03f * speed;
    d.size_end = 1.2f + 0.10f * speed;
    d.alpha_start = 0.05f;
    d.alpha_end = 0;
    d.fade_in = 0.05f;
    d.turbulence = 1.5f;
    d.eddy_size = 1.5f;
    d.stretch = 0.13f;
    dai_particles_burst_at(particles(), &d, s.at, count);
}

void tear_off(dai_vec3 at, float strength, uint32_t seed) {
    dai_emitter_desc d = water_look(DAI_BLEND_FLAKE, seed);
    d.wind = storm_wind();
    d.direction = dai_vec3{ d.wind.x, 2.5f, d.wind.z };
    d.speed = 0.5f * std::hypot(d.wind.x, d.wind.z);
    d.spread_deg = 9;
    d.lifetime = 1.3f;
    d.gravity = 0.15f;
    d.drag = 1.6f;
    d.size_start = 0.35f;
    d.size_end = 2.6f;
    d.alpha_start = 0.1f * strength;
    d.alpha_end = 0;
    d.fade_in = 0.2f;
    d.stretch = 0.12f;
    d.box = dai_vec3{ 2.5f, 0.2f, 2.5f };
    dai_particles_burst_at(particles(), &d, at, 6);
}

}  // namespace

void throw_drops(const Splash &s, uint32_t seed) {
    const float much = storm_spray() * std::min(1.0f, s.power / 5) * std::min(1.6f, 0.4f + s.wide * 0.3f);
    if (!state().feel.particles || much <= 0) return;
    const float speed = std::min(FASTEST, s.power * THROWN);
    throw_heavy(s, speed, (uint32_t)std::min(MOST_DROPS, 180 * much), seed * 2);
    throw_mist(s, speed, (uint32_t)std::min(MOST_PUFFS, 14 + 130 * much), seed * 2 + 1);
}

void throw_spindrift(dai_vec3 eye, float level, uint32_t tick) {
    const float strength = std::max(0.0f, storm_strength() - BEGINS) / (1 - BEGINS) * std::min(1.0f, storm_spray());
    if (!state().feel.particles || strength <= 0) return;
    for (uint32_t i = 0; i < TRIES; ++i) {
        const uint32_t seed = tick * TRIES + i;
        if (chance(seed, 60) > strength) continue;
        const float turn = 6.2832f * chance(seed, 61), away = NEAREST + (FARTHEST - NEAREST) * std::sqrt(chance(seed, 62));
        const float x = eye.x + std::cos(turn) * away, z = eye.z + std::sin(turn) * away;
        WaterPoint w;
        if (water_at(x, z, &w) && w.y - level > CREST * sea_height()) tear_off(dai_vec3{ x, w.y, z }, strength, seed);
    }
}

}  // namespace daigame
