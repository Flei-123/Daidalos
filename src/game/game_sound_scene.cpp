// Where sounds are in the world: they stay on their nodes, walls muffle them
// and reverb zones answer them. None of it touches the simulation.
#include "game_state.hpp"

#include "dai_audio_control.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace daigame {
namespace {

// Rays are the expensive part: a fixed number per tick, shared round robin, so
// a hundred sounds cost no more than four (each is refreshed a little later).
constexpr int RAYS_PER_TICK = 12;
constexpr int RAYS_PER_SOUND = 3;           // centre and both sides: soft edges
constexpr float RAY_SPREAD = 0.4f;          // m to each side of the source
// Source and ear usually sit inside a body of their own.
constexpr float RAY_END_MARGIN = 0.5f;
const char *const REVERB_SOURCE_BUS = "sfx";

float length_of(dai_vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
dai_vec3 minus(dai_vec3 a, dai_vec3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
dai_vec3 along(dai_vec3 a, dai_vec3 dir, float t) { return { a.x + dir.x * t, a.y + dir.y * t, a.z + dir.z * t }; }

dai_vec3 rotate(dai_quat q, dai_vec3 v) {
    const dai_vec3 u{ q.x, q.y, q.z };
    const dai_vec3 t{ 2 * (u.y * v.z - u.z * v.y), 2 * (u.z * v.x - u.x * v.z), 2 * (u.x * v.y - u.y * v.x) };
    return { v.x + q.w * t.x + u.y * t.z - u.z * t.y, v.y + q.w * t.y + u.z * t.x - u.x * t.z,
             v.z + q.w * t.z + u.x * t.y - u.y * t.x };
}

float blocked_share(const LiveSound &sound, dai_vec3 ear) {
    const dai_vec3 to = minus(sound.position, ear);
    const float distance = length_of(to);
    if (distance <= 2 * RAY_END_MARGIN) return 0;
    const dai_vec3 dir{ to.x / distance, to.y / distance, to.z / distance };
    const float flat = std::sqrt(dir.x * dir.x + dir.z * dir.z);
    const dai_vec3 side = flat > 1e-3f ? dai_vec3{ -dir.z / flat, 0, dir.x / flat } : dai_vec3{ 1, 0, 0 };
    const dai_vec3 from = along(ear, dir, RAY_END_MARGIN);
    const dai_vec3 target = along(sound.position, dir, -RAY_END_MARGIN);
    std::vector<dai_node> ignoring;
    if (sound.follow != DAI_INVALID_NODE) ignoring.push_back(sound.follow);
    int blocked = 0;
    for (int ray = 0; ray < RAYS_PER_SOUND; ++ray) {
        const dai_vec3 aim = along(target, side, RAY_SPREAD * (float)(ray - 1));
        blocked += clear_line(from, aim, ignoring) ? 0 : 1;
    }
    return (float)blocked / RAYS_PER_SOUND;
}

void camera_listens() {
    State &g = state();
    SoundScene &scene = g.run.sounds;
    if (scene.script_listener) return;
    dai_vec3 position{};
    dai_quat rotation{};
    if (g.camera == DAI_INVALID_NODE || !live_transform(g.camera, &position, &rotation)) return;
    scene.listener = position;
    dai_audio_listener(g.audio, position, rotate(rotation, { 0, 0, -1 }), rotate(rotation, { 0, 1, 0 }),
                       dai_vec3{ 0, 0, 0 });
}

void follow_and_retire(double dt) {
    State &g = state();
    std::vector<LiveSound> &live = g.run.sounds.live;
    live.erase(std::remove_if(live.begin(), live.end(),
                              [&](const LiveSound &s) { return !dai_audio_playing(g.audio, s.handle); }),
               live.end());
    for (LiveSound &sound : live) {
        dai_vec3 now{};
        if (sound.follow == DAI_INVALID_NODE || !live_transform(sound.follow, &now, nullptr)) continue;
        const float per_second = dt > 0 ? (float)(1.0 / dt) : 0.0f;
        const dai_vec3 moved = minus(now, sound.position);
        sound.position = now;
        dai_audio_move(g.audio, sound.handle, now,
                       { moved.x * per_second, moved.y * per_second, moved.z * per_second });
    }
}

void muffle() {
    State &g = state();
    SoundScene &scene = g.run.sounds;
    const size_t count = std::min<size_t>(scene.live.size(), RAYS_PER_TICK / RAYS_PER_SOUND);
    for (size_t i = 0; i < count; ++i) {
        const LiveSound &sound = scene.live[scene.next_ray++ % scene.live.size()];
        dai_audio_occlusion(g.audio, sound.handle, blocked_share(sound, scene.listener));
    }
}

// A zone is a reverb bus of its own that the effects bus sends into.
void build_zones() {
    State &g = state();
    SoundScene &scene = g.run.sounds;
    scene.zones_built = true;
    if (!g.doc) return;
    for (dai_node node : all_nodes(g.doc)) {
        const dai_node_desc *record = dai_doc_peek(g.doc, node);
        if (!record || !record->reverb) continue;
        const dai_node_desc &desc = *record;
        ReverbZone zone{ node, "reverb:" + std::to_string((uint32_t)node), desc.reverb_level,
                         desc.reverb_fade,
                         { desc.reverb_size.x / 2, desc.reverb_size.y / 2, desc.reverb_size.z / 2 } };
        char effects[96];
        std::snprintf(effects, sizeof(effects), "[{\"type\":\"reverb\",\"decay\":%.3f,\"mix\":1}]",
                      desc.reverb_decay);
        dai_audio_bus_create(g.audio, zone.bus.c_str(), "master");
        if (!dai_audio_bus_effects(g.audio, zone.bus.c_str(), effects))
            log("audio: reverb zone '%s' got no reverb (decay %.2f)", node_name(node).c_str(), desc.reverb_decay);
        scene.zones.push_back(std::move(zone));
    }
}

// 1 inside the box, falling to 0 over `fade` metres outside of it.
float zone_weight(const ReverbZone &zone, dai_vec3 ear) {
    dai_vec3 centre{};
    dai_quat rotation{};
    if (!live_transform(zone.node, &centre, &rotation)) return 0;
    const dai_vec3 local = rotate({ -rotation.x, -rotation.y, -rotation.z, rotation.w }, minus(ear, centre));
    const dai_vec3 outside{ std::max(0.0f, std::fabs(local.x) - zone.half.x),
                            std::max(0.0f, std::fabs(local.y) - zone.half.y),
                            std::max(0.0f, std::fabs(local.z) - zone.half.z) };
    const float distance = length_of(outside);
    if (distance <= 0) return 1;
    return zone.fade > 0 ? std::max(0.0f, 1.0f - distance / zone.fade) : 0.0f;
}

void reverb() {
    State &g = state();
    SoundScene &scene = g.run.sounds;
    if (!scene.zones_built) build_zones();
    for (const ReverbZone &zone : scene.zones)
        dai_audio_bus_send(g.audio, REVERB_SOURCE_BUS, zone.bus.c_str(),
                           zone.level * zone_weight(zone, scene.listener));
}

}  // namespace

void track_sound(uint32_t handle, dai_vec3 position, dai_node follow) {
    State &g = state();
    LiveSound sound{ handle, follow, position };
    // it starts muffled instead of turning dull a moment later
    dai_audio_occlusion(g.audio, handle, blocked_share(sound, g.run.sounds.listener));
    g.run.sounds.live.push_back(sound);
}

void update_sound_scene(double dt) {
    camera_listens();
    follow_and_retire(dt);
    muffle();
    reverb();
}

// The mixer outlives a run, so its sends have to be closed by hand.
void clear_sound_scene() {
    State &g = state();
    for (const ReverbZone &zone : g.run.sounds.zones)
        dai_audio_bus_send(g.audio, REVERB_SOURCE_BUS, zone.bus.c_str(), 0.0f);
    g.run.sounds = SoundScene();
}

void rebuild_reverb_zones() {
    State &g = state();
    if (!g.audio) return;
    for (const ReverbZone &zone : g.run.sounds.zones)
        dai_audio_bus_send(g.audio, REVERB_SOURCE_BUS, zone.bus.c_str(), 0.0f);
    g.run.sounds.zones.clear();
    g.run.sounds.zones_built = false;
}

}  // namespace daigame
