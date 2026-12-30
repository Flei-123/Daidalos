// Joints and vehicles: creating, destroying, driving and replaying them.

#include "dai_world.hpp"

using namespace dai;
using namespace daiengine;

namespace {

JointSlot *resolve_constraint(dai_world *w, uint32_t handle, bool vehicle) {
    if (!w || handle == 0 || slot_of(handle) >= w->jslots.size()) return nullptr;
    JointSlot &slot = w->jslots[slot_of(handle)];
    const bool match = slot.alive && slot.generation == gen_of(handle) && slot.is_vehicle == vehicle;
    return match ? &slot : nullptr;
}

uint32_t &live_count(dai_world *w, const JointSlot &j) {
    return j.is_vehicle ? w->live_vehicles : w->live_joints;
}

uint32_t free_slot(const dai_world *w) {
    for (uint32_t i = 0; i < w->jslots.size(); ++i)
        if (!w->jslots[i].alive) return i;
    return UINT32_MAX;
}

// Spawns what was just written into the slot and logs it for rollback.
uint32_t commit_constraint(dai_world *w, uint32_t slot) {
    JointSlot &j = w->jslots[slot];
    j.created_tick = w->tick;
    j.destroyed_tick = UINT64_MAX;
    j.input = {};
    if (!spawn_constraint(w, slot)) return 0;
    if (!w->replaying && !w->in_callback) {
        Command c;
        c.tick = w->tick; c.slot = slot;
        c.type = j.is_vehicle ? CmdType::CreateVehicle : CmdType::CreateJoint;
        c.a = dai_vec3{ (float)j.slot_a, (float)j.slot_b, 0.0f };
        if (j.is_vehicle) {
            w->cmd_vdescs.push_back(j.vehicle);
            c.desc_index = (int32_t)w->cmd_vdescs.size() - 1;
        } else {
            w->cmd_jdescs.push_back(j.desc);
            c.desc_index = (int32_t)w->cmd_jdescs.size() - 1;
        }
        log_cmd(w, c);
    }
    return pack(slot, j.generation);
}

void destroy_slot(dai_world *w, uint32_t slot) {
    w->jslots[slot].destroyed_tick = w->tick;
    despawn_constraint(w, slot);
    Command c; c.tick = w->tick; c.type = CmdType::DestroyJoint; c.slot = slot;
    log_cmd(w, c);
}

void apply_input(dai_world *w, uint32_t slot, const dai_vehicle_input &input) {
    w->jslots[slot].input = input;
    w->phys->drive(slot, input);
}

void replay_create(dai_world *w, const Command &c) {
    if (c.slot >= w->jslots.size() || w->jslots[c.slot].alive || c.desc_index < 0) return;
    JointSlot &j = w->jslots[c.slot];
    j.is_vehicle = c.type == CmdType::CreateVehicle;
    if (j.is_vehicle) j.vehicle = w->cmd_vdescs[(size_t)c.desc_index];
    else j.desc = w->cmd_jdescs[(size_t)c.desc_index];
    j.slot_a = (uint32_t)c.a.x;
    j.slot_b = (uint32_t)c.a.y;
    j.created_tick = c.tick;
    j.destroyed_tick = UINT64_MAX;
    j.input = {};
    spawn_constraint(w, c.slot);
}

}  // namespace

namespace daiengine {

bool spawn_constraint(dai_world *w, uint32_t slot) {
    JointSlot &j = w->jslots[slot];
    const bool made = j.is_vehicle ? w->phys->create_vehicle(slot, j.vehicle, j.slot_a)
                                   : w->phys->create_joint(slot, j.desc, j.slot_a, j.slot_b);
    if (!made) return false;
    j.alive = true;
    ++live_count(w, j);
    return true;
}

void despawn_constraint(dai_world *w, uint32_t slot) {
    JointSlot &j = w->jslots[slot];
    if (!j.alive) return;
    w->phys->destroy_joint(slot);
    j.alive = false;
    j.generation++;
    --live_count(w, j);
}

void destroy_constraints_of(dai_world *w, uint32_t body_slot) {
    for (uint32_t i = 0; i < w->jslots.size(); ++i) {
        const JointSlot &j = w->jslots[i];
        if (j.alive && (j.slot_a == body_slot || j.slot_b == body_slot)) destroy_slot(w, i);
    }
}

void replay_constraint(dai_world *w, const Command &c) {
    if (c.type == CmdType::CreateJoint || c.type == CmdType::CreateVehicle) return replay_create(w, c);
    if (c.slot >= w->jslots.size() || !w->jslots[c.slot].alive) return;
    if (c.type == CmdType::Motor) w->phys->set_motor(c.slot, (int)c.a.x, c.a.y);
    else if (c.type == CmdType::Drive) apply_input(w, c.slot, { c.a.x, c.a.y, c.a.z, c.b.x });
    else {
        w->jslots[c.slot].destroyed_tick = c.tick;
        despawn_constraint(w, c.slot);
    }
}

}  // namespace daiengine

extern "C" {

dai_joint dai_joint_create(dai_world *w, const dai_joint_desc *desc) {
    if (!w || !desc) return DAI_INVALID_JOINT;
    if (!resolve(w, desc->a)) { set_err(w, "joint body a is invalid"); return DAI_INVALID_JOINT; }
    if (desc->b != DAI_INVALID_BODY && !resolve(w, desc->b)) {
        set_err(w, "joint body b is invalid");
        return DAI_INVALID_JOINT;
    }
    const uint32_t slot = free_slot(w);
    if (slot == UINT32_MAX) { set_err(w, "joint limit reached"); return DAI_INVALID_JOINT; }

    JointSlot &j = w->jslots[slot];
    j.is_vehicle = false;
    j.desc   = *desc;
    j.slot_a = slot_of(desc->a);
    j.slot_b = desc->b == DAI_INVALID_BODY ? UINT32_MAX : slot_of(desc->b);
    const dai_joint handle = commit_constraint(w, slot);
    if (handle == DAI_INVALID_JOINT) set_err(w, "joint could not be created");
    return handle;
}

dai_result dai_joint_destroy(dai_world *w, dai_joint handle) {
    if (!w) return DAI_ERR_INVALID_ARG;
    if (!resolve_constraint(w, handle, false)) return DAI_ERR_NOT_FOUND;
    destroy_slot(w, slot_of(handle));
    return DAI_OK;
}

dai_result dai_joint_set_motor(dai_world *w, dai_joint handle, int motor_state, float target) {
    if (!w) return DAI_ERR_INVALID_ARG;
    if (!resolve_constraint(w, handle, false)) return DAI_ERR_NOT_FOUND;
    w->phys->set_motor(slot_of(handle), motor_state, target);
    Command c; c.tick = w->tick; c.type = CmdType::Motor; c.slot = slot_of(handle);
    c.a = dai_vec3{ (float)motor_state, target, 0.0f };
    log_cmd(w, c);
    return DAI_OK;
}

dai_result dai_joint_get(dai_world *w, dai_joint handle, dai_joint_state *out) {
    if (!w || !out) return DAI_ERR_INVALID_ARG;
    if (!resolve_constraint(w, handle, false)) return DAI_ERR_NOT_FOUND;
    if (!w->phys->get_joint_state(slot_of(handle), out->position, out->speed)) return DAI_ERR_NOT_FOUND;
    return DAI_OK;
}

int      dai_joint_valid(dai_world *w, dai_joint j) { return resolve_constraint(w, j, false) ? 1 : 0; }
uint32_t dai_joint_count(dai_world *w) { return w ? w->live_joints : 0; }

dai_vehicle dai_vehicle_create(dai_world *w, const dai_vehicle_desc *desc) {
    if (!w || !desc) return DAI_INVALID_VEHICLE;
    const BodySlot *chassis = resolve(w, desc->chassis);
    if (!chassis || chassis->desc.motion != DAI_DYNAMIC) {
        set_err(w, "vehicle chassis must be a dynamic body");
        return DAI_INVALID_VEHICLE;
    }
    if (desc->wheel_count == 0 || desc->wheel_count > DAI_MAX_WHEELS) {
        set_err(w, "vehicle needs 1 to 8 wheels");
        return DAI_INVALID_VEHICLE;
    }
    const uint32_t slot = free_slot(w);
    if (slot == UINT32_MAX) { set_err(w, "vehicle limit reached"); return DAI_INVALID_VEHICLE; }

    JointSlot &j = w->jslots[slot];
    j.is_vehicle = true;
    j.vehicle = *desc;
    j.slot_a = slot_of(desc->chassis);
    j.slot_b = UINT32_MAX;
    const dai_vehicle handle = commit_constraint(w, slot);
    if (handle == DAI_INVALID_VEHICLE) set_err(w, "vehicle could not be created (physics backend)");
    return handle;
}

dai_result dai_vehicle_destroy(dai_world *w, dai_vehicle v) {
    if (!w) return DAI_ERR_INVALID_ARG;
    if (!resolve_constraint(w, v, true)) return DAI_ERR_NOT_FOUND;
    destroy_slot(w, slot_of(v));
    return DAI_OK;
}

dai_result dai_vehicle_drive(dai_world *w, dai_vehicle v, const dai_vehicle_input *input) {
    if (!w || !input) return DAI_ERR_INVALID_ARG;
    if (!resolve_constraint(w, v, true)) return DAI_ERR_NOT_FOUND;
    apply_input(w, slot_of(v), *input);
    Command c; c.tick = w->tick; c.type = CmdType::Drive; c.slot = slot_of(v);
    c.a = dai_vec3{ input->throttle, input->steer, input->brake };
    c.b = dai_vec3{ input->handbrake, 0.0f, 0.0f };
    log_cmd(w, c);
    return DAI_OK;
}

dai_result dai_vehicle_get_state(dai_world *w, dai_vehicle v, dai_vehicle_state *out) {
    if (!w || !out) return DAI_ERR_INVALID_ARG;
    if (!resolve_constraint(w, v, true)) return DAI_ERR_NOT_FOUND;
    return w->phys->get_vehicle(slot_of(v), *out) ? DAI_OK : DAI_ERR_NOT_FOUND;
}

dai_result dai_vehicle_get_wheel(dai_world *w, dai_vehicle v, uint32_t wheel, dai_wheel_state *out) {
    if (!w || !out) return DAI_ERR_INVALID_ARG;
    if (!resolve_constraint(w, v, true)) return DAI_ERR_NOT_FOUND;
    uint32_t ground = UINT32_MAX;
    const JointSlot &j = w->jslots[slot_of(v)];
    if (!w->phys->get_wheel(slot_of(v), j.vehicle, wheel, *out, ground)) return DAI_ERR_NOT_FOUND;
    const bool body = ground < w->slots.size() && w->slots[ground].alive;
    out->ground = body ? pack(ground, w->slots[ground].generation) : DAI_INVALID_BODY;
    return DAI_OK;
}

}  // extern "C"
