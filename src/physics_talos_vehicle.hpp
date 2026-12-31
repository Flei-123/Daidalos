// Daidalos vehicles in Talos terms. Used by physics_talos.cpp only.
#pragma once

#include "dai_vehicle.h"
#include "talos.h"

namespace dai::talos_vehicle {

tal_vehicle *create(tal_world *world, tal_body_id chassis, const dai_vehicle_desc &desc);
void         drive(tal_world *world, tal_vehicle *vehicle, tal_body_id chassis, const dai_vehicle_input &input);
void         read_state(const tal_vehicle *vehicle, dai_vehicle_state &out);
bool         read_wheel(const tal_world *world, const tal_vehicle *vehicle, tal_body_id chassis,
                        const dai_vehicle_desc &desc, uint32_t wheel, dai_wheel_state &out, tal_body_id &ground);

}  // namespace dai::talos_vehicle
