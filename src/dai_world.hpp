// What the engine core's own files share: the world and the few helpers that
// look things up in it or record a change. Not part of any public API.
#pragma once

#include "dai_internal.hpp"
#include "dai_query.h"

#include <cstdio>
#include <vector>

struct dai_world {
    dai_config cfg{};
    float      dt   = 1.0f / 60.0f;
    double     dt_d = 1.0 / 60.0;      // accumulator maths; float would lose a tick
    dai_tick   tick = 0;
    dai::Rng   rng;

    dai::IPhysicsBackend *phys = nullptr;

    // The terrain as last set, kept for queries the backend cannot answer.
    std::vector<float> terrain_heights;
    dai_terrain_shape  terrain{};           // .heights is not kept
    uint64_t           terrain_revision = 0;

    std::vector<dai::BodySlot> slots;
    // One past the highest slot that ever held a body. Slots are handed out from
    // the bottom, so whoever visits all bodies stops here, not at max_bodies.
    uint32_t                   slot_end = 0;
    uint32_t                   live_bodies = 0;

    // Joints and vehicles share these slots: both are constraints between
    // bodies with the same life.
    std::vector<dai::JointSlot> jslots;
    uint32_t                    live_joints = 0;
    uint32_t                    live_vehicles = 0;

    std::vector<dai::Command>    cmds;          // append only, sorted by tick
    std::vector<dai_body_desc>   cmd_descs;
    std::vector<std::vector<dai_compound_part>> cmd_parts;
    std::vector<dai_joint_desc>  cmd_jdescs;
    std::vector<dai_vehicle_desc> cmd_vdescs;

    struct InputRec { dai_input in{}; bool set = false; dai_tick tick = UINT64_MAX; };
    std::vector<InputRec> inputs;
    uint32_t              input_ring = 256;

    std::vector<dai::Snapshot> snaps;
    uint32_t                   snap_ring = 64;

    std::vector<dai::PendingAudio> audio;
    dai_audio_backend             *audio_be = nullptr;

    std::vector<dai::ContactEvent> contact_scratch;

    double   accumulator = 0.0;
    uint64_t ticks_sim = 0, ticks_resim = 0;
    uint32_t rollbacks = 0;
    double   last_ms = 0.0, sum_ms = 0.0;
    bool     replaying = false;
    bool     in_callback = false;

    dai_tick_fn tick_fn  = nullptr;
    void       *tick_usr = nullptr;

    char err[256] = {0};
};

namespace daiengine {

inline void set_err(dai_world *w, const char *msg) {
    if (w) std::snprintf(w->err, sizeof(w->err), "%s", msg);
}

// Handles are slot + 1 in the low 24 bits and the slot's generation above.
inline uint32_t pack(uint32_t slot, uint32_t gen) { return (slot + 1) | (gen << 24); }
inline uint32_t slot_of(uint32_t handle) { return (handle & 0x00ffffffu) - 1; }
inline uint32_t gen_of(uint32_t handle) { return handle >> 24; }

inline dai::BodySlot *resolve(dai_world *w, dai_body b) {
    if (b == DAI_INVALID_BODY || slot_of(b) >= w->slots.size()) return nullptr;
    dai::BodySlot &slot = w->slots[slot_of(b)];
    return slot.alive && slot.generation == gen_of(b) ? &slot : nullptr;
}

inline void log_cmd(dai_world *w, const dai::Command &c) {
    if (w->replaying) return;    // replay reads the log, it never writes it
    if (w->in_callback) return;  // the callback re-issues its own commands on replay
    w->cmds.push_back(c);
}

// dai_solids.cpp: does `filter` let the body in this slot through?
bool body_accepted(const dai_world *w, uint32_t slot, const dai_ray_filter &filter);

// dai_constraints.cpp: joints and vehicles.
bool spawn_constraint(dai_world *w, uint32_t slot);
void despawn_constraint(dai_world *w, uint32_t slot);
void destroy_constraints_of(dai_world *w, uint32_t body_slot);
void replay_constraint(dai_world *w, const dai::Command &c);

}  // namespace daiengine
