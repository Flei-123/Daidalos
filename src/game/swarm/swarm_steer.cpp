#include "swarm_steer.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const float TURN = 6.0f;            // rad/s
const float PUSH = 0.5f;            // of an overlap taken back per tick, by each of the two

float roll(uint32_t seed, uint32_t index, uint32_t use) {
    uint32_t h = (seed * 2654435761u) ^ (index * 2246822519u) ^ (use * 3266489917u);
    h ^= h >> 15;
    h *= 2654435761u;
    h ^= h >> 13;
    return (float)(h & 0xFFFFFFu) / (float)0x1000000u;
}

float flat_distance(dai_vec3 a, dai_vec3 b) { return std::hypot(a.x - b.x, a.z - b.z); }

void walk(Walker &w, dai_vec3 goal, const SwarmRules &rules, float dt) {
    w.arrived = flat_distance(w.position, goal) <= rules.stop;
    const dai_vec3 to = w.arrived ? goal : w.waypoint;
    const float dx = to.x - w.position.x, dz = to.z - w.position.z, far = std::hypot(dx, dz);
    if (far < 1e-3f) return;
    const float want = std::atan2(dx, dz);
    const float turn = std::remainder(want - w.yaw, 6.2831853f);
    w.yaw += std::max(-TURN * dt, std::min(TURN * dt, turn));
    if (w.arrived) return;
    const float step = std::min(far, rules.speed * w.pace * dt);
    w.position.x += dx / far * step;
    w.position.z += dz / far * step;
    w.position.y += (w.waypoint.y - w.position.y) * std::min(1.0f, step / far);
}

// Pairs that are too close give way, half each; one that stands already gives less.
void keep_apart(std::vector<Walker> &walkers, float spacing) {
    for (size_t i = 0; i < walkers.size(); ++i)
        for (size_t j = i + 1; j < walkers.size(); ++j) {
            Walker &a = walkers[i], &b = walkers[j];
            const float dx = b.position.x - a.position.x, dz = b.position.z - a.position.z;
            const float far = std::hypot(dx, dz), overlap = spacing - far;
            if (overlap <= 0) continue;
            const float ux = far > 1e-4f ? dx / far : 1, uz = far > 1e-4f ? dz / far : 0;
            const float give_a = a.arrived && !b.arrived ? 0.25f : 1, give_b = b.arrived && !a.arrived ? 0.25f : 1;
            const float share = overlap * PUSH / (give_a + give_b);
            a.position.x -= ux * share * give_a;
            a.position.z -= uz * share * give_a;
            b.position.x += ux * share * give_b;
            b.position.z += uz * share * give_b;
        }
}

}  // namespace

std::vector<Walker> swarm_start(uint32_t count, dai_vec3 middle, dai_vec3 box, float spacing, uint32_t seed) {
    std::vector<Walker> out(count);
    for (uint32_t i = 0; i < count; ++i) {
        Walker &w = out[i];
        w.position = { middle.x + (roll(seed, i, 0) - 0.5f) * box.x, middle.y,
                       middle.z + (roll(seed, i, 1) - 0.5f) * box.z };
        w.waypoint = w.position;
        w.phase = roll(seed, i, 2);
        w.pace = 0.8f + 0.4f * roll(seed, i, 3);
        w.yaw = (roll(seed, i, 4) - 0.5f) * 1.2f;
    }
    // a few rounds so nobody starts inside another
    for (int round = 0; round < 20; ++round) keep_apart(out, spacing);
    return out;
}

void swarm_step(std::vector<Walker> &walkers, dai_vec3 goal, const SwarmRules &rules, float dt) {
    for (Walker &w : walkers) walk(w, goal, rules, dt);
    keep_apart(walkers, rules.spacing);
    for (Walker &w : walkers) w.walked += dt * w.pace;
}

}  // namespace daigame
