// body.drive() and body.vehicleState() for behaviours, the same in the game and
// in the editor. The including file says where its document sync is:
//
//     #define DAI_VEHICLE_SYNC daigame::doc_sync()
//     #include "dai_vehicle_host.inl"
//
// Expected in scope: dai_doc.h and dai_vehicle.h.

#ifndef DAI_VEHICLE_SYNC
#error "define DAI_VEHICLE_SYNC to this host's dai_doc_sync* before including"
#endif

namespace {

inline dai_world *vehicle_world() {
    dai_doc_sync *sync = DAI_VEHICLE_SYNC;
    return sync ? dai_scene_world(dai_doc_sync_scene(sync)) : nullptr;
}

inline dai_vehicle vehicle_of(double node) {
    return dai_doc_sync_vehicle(DAI_VEHICLE_SYNC, (dai_node)(uint32_t)node);
}

// pedals: throttle, steer, brake, handbrake
int sp_drive(double node, const double *pedals, void *) {
    const dai_vehicle_input input{ (float)pedals[0], (float)pedals[1], (float)pedals[2], (float)pedals[3] };
    dai_world *world = vehicle_world();
    return world && dai_vehicle_drive(world, vehicle_of(node), &input) == DAI_OK;
}

// out: speed in m/s, engine rpm, gear
int sp_vehicle_state(double node, double *out, void *) {
    dai_vehicle_state state{};
    dai_world *world = vehicle_world();
    if (!world || dai_vehicle_get_state(world, vehicle_of(node), &state) != DAI_OK) return 0;
    out[0] = state.speed;
    out[1] = state.engine_rpm;
    out[2] = state.gear;
    return 1;
}

}  // namespace
