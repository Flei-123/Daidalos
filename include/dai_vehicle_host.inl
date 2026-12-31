// body.drive(), body.vehicleState() and body.wheelState() for behaviours, the same in the game and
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

// out: see dai_script_play_host
int sp_wheel_state(double node, int index, double *out, void *) {
    dai_wheel_state wheel{};
    dai_world *world = vehicle_world();
    if (!world || index < 0 || dai_vehicle_get_wheel(world, vehicle_of(node), (uint32_t)index, &wheel) != DAI_OK) return 0;
    const dai_node ground = wheel.ground != DAI_INVALID_BODY ? dai_doc_sync_node_of_body(DAI_VEHICLE_SYNC, wheel.ground) : 0;
    const double values[DAI_WHEEL_VALUES] = { (double)wheel.contact, (double)wheel.sliding, wheel.load, wheel.slip, wheel.side_slip,
                                             wheel.travel, wheel.position.x, wheel.position.y, wheel.position.z, (double)ground };
    for (int i = 0; i < DAI_WHEEL_VALUES; ++i) out[i] = values[i];
    return 1;
}

}  // namespace
