/* The vehicle and wheel fields of a node, listed once: the scene file and the
 * property names of scripts and agents both read this table. */
#ifndef DAI_VEHICLE_FIELDS_H
#define DAI_VEHICLE_FIELDS_H

#include "dai_doc.h"

#include <cstddef>
#include <cstring>

namespace daivehicle {

struct Field {
    const char *key;       /* in the scene file          */
    const char *property;  /* for scripts and scene.set  */
    size_t      offset;    /* in dai_node_desc           */
    bool        integer;   /* int, otherwise float       */
};

#define DAI_FIELD(key, property, member, integer) { key, property, offsetof(dai_node_desc, member), integer }
inline constexpr Field kFields[] = {
    DAI_FIELD("vehicle", "vehicle.enabled", vehicle, true),
    DAI_FIELD("enginetorque", "vehicle.engineTorque", engine_torque, false),
    DAI_FIELD("braketorque", "vehicle.brakeTorque", brake_torque, false),
    DAI_FIELD("springtravel", "vehicle.suspensionTravel", suspension_travel, false),
    DAI_FIELD("springfrequency", "vehicle.suspensionFrequency", suspension_frequency, false),
    DAI_FIELD("springdamping", "vehicle.suspensionDamping", suspension_damping, false),
    DAI_FIELD("antiroll", "vehicle.antiRoll", anti_roll, false),
    DAI_FIELD("wheel", "wheel.enabled", wheel, true),
    DAI_FIELD("wheelradius", "wheel.radius", wheel_radius, false),
    DAI_FIELD("wheelwidth", "wheel.width", wheel_width, false),
    DAI_FIELD("wheelsteer", "wheel.steer", wheel_steer, false),
    DAI_FIELD("wheeldriven", "wheel.driven", wheel_driven, true),
    DAI_FIELD("wheelhandbrake", "wheel.handbrake", wheel_handbrake, true),
};
#undef DAI_FIELD

inline float *float_at(dai_node_desc &r, const Field &f) { return (float *)((char *)&r + f.offset); }
inline int   *int_at(dai_node_desc &r, const Field &f) { return (int *)((char *)&r + f.offset); }

/* by == &Field::key or &Field::property */
inline const Field *find(const char *name, const char *const Field::*by) {
    for (const Field &f : kFields)
        if (!std::strcmp(f.*by, name)) return &f;
    return nullptr;
}

}  // namespace daivehicle

#endif
