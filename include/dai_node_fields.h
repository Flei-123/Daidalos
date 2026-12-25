/* The fields of the vehicle, wheel, terrain, water and scatter components,
 * listed once: the scene file and the property names of scripts, films and
 * agents all read this table. What the fields mean: dai_doc.h. */
#ifndef DAI_NODE_FIELDS_H
#define DAI_NODE_FIELDS_H

#include "dai_doc.h"

#include <cstddef>
#include <cstring>

namespace dainode {

enum class Kind { INTEGER, NUMBER, VECTOR, TEXT };

struct Field {
    const char *key;       /* in the scene file          */
    const char *property;  /* for scripts and scene.set  */
    size_t      offset;    /* in dai_node_desc           */
    size_t      size;      /* bytes, the room of a TEXT  */
    Kind        kind;
};

#define DAI_FIELD(key, property, member, kind) \
    { key, property, offsetof(dai_node_desc, member), sizeof(dai_node_desc::member), Kind::kind }
inline constexpr Field kFields[] = {
    DAI_FIELD("vehicle", "vehicle.enabled", vehicle, INTEGER),
    DAI_FIELD("enginetorque", "vehicle.engineTorque", engine_torque, NUMBER),
    DAI_FIELD("braketorque", "vehicle.brakeTorque", brake_torque, NUMBER),
    DAI_FIELD("springtravel", "vehicle.suspensionTravel", suspension_travel, NUMBER),
    DAI_FIELD("springfrequency", "vehicle.suspensionFrequency", suspension_frequency, NUMBER),
    DAI_FIELD("springdamping", "vehicle.suspensionDamping", suspension_damping, NUMBER),
    DAI_FIELD("antiroll", "vehicle.antiRoll", anti_roll, NUMBER),
    DAI_FIELD("wheel", "wheel.enabled", wheel, INTEGER),
    DAI_FIELD("wheelradius", "wheel.radius", wheel_radius, NUMBER),
    DAI_FIELD("wheelwidth", "wheel.width", wheel_width, NUMBER),
    DAI_FIELD("wheelsteer", "wheel.steer", wheel_steer, NUMBER),
    DAI_FIELD("wheeldriven", "wheel.driven", wheel_driven, INTEGER),
    DAI_FIELD("wheelhandbrake", "wheel.handbrake", wheel_handbrake, INTEGER),

    DAI_FIELD("terrain", "terrain.enabled", terrain, INTEGER),
    DAI_FIELD("terrainheights", "terrain.heights", terrain_heights, TEXT),
    DAI_FIELD("terrainsize", "terrain.size", terrain_size, NUMBER),
    DAI_FIELD("terrainlow", "terrain.low", terrain_low, NUMBER),
    DAI_FIELD("terrainhigh", "terrain.high", terrain_high, NUMBER),
    DAI_FIELD("terrainweights", "terrain.weights", terrain_weights, TEXT),
    DAI_FIELD("terraindetail", "terrain.detail", terrain_detail, NUMBER),

    DAI_FIELD("water", "water.enabled", water, INTEGER),
    DAI_FIELD("watersize", "water.size", water_size, VECTOR),
    DAI_FIELD("watercolor", "water.color", water_color, VECTOR),
    DAI_FIELD("waterdeepcolor", "water.deepColor", water_deep_color, VECTOR),
    DAI_FIELD("waterdeepat", "water.deepAt", water_deep_at, NUMBER),
    DAI_FIELD("watershorefade", "water.shoreFade", water_shore_fade, NUMBER),
    DAI_FIELD("waterwavesize", "water.waveSize", water_wave_size, NUMBER),
    DAI_FIELD("waterwavestrength", "water.waveStrength", water_wave_strength, NUMBER),
    DAI_FIELD("waterflow", "water.flow", water_flow, VECTOR),

    DAI_FIELD("scatter", "scatter.enabled", scatter, INTEGER),
    DAI_FIELD("scatterplaces", "scatter.places", scatter_places, TEXT),
    DAI_FIELD("scatterdensity", "scatter.density", scatter_density, NUMBER),
    DAI_FIELD("scattersize", "scatter.size", scatter_size, VECTOR),
    DAI_FIELD("scatterslope", "scatter.slope", scatter_slope, NUMBER),
    DAI_FIELD("scatterlow", "scatter.low", scatter_low, NUMBER),
    DAI_FIELD("scatterhigh", "scatter.high", scatter_high, NUMBER),
    DAI_FIELD("scattersmallest", "scatter.smallest", scatter_smallest, NUMBER),
    DAI_FIELD("scatterlargest", "scatter.largest", scatter_largest, NUMBER),
    DAI_FIELD("scattertint", "scatter.tint", scatter_tint, NUMBER),
    DAI_FIELD("scatterseed", "scatter.seed", scatter_seed, INTEGER),
    DAI_FIELD("scatterfar", "scatter.far", scatter_far, NUMBER),
};
#undef DAI_FIELD

template <class T> T *at(dai_node_desc &r, const Field &f) { return (T *)((char *)&r + f.offset); }
template <class T> const T *at(const dai_node_desc &r, const Field &f) { return (const T *)((const char *)&r + f.offset); }

/* by == &Field::key or &Field::property */
inline const Field *find(const char *name, const char *const Field::*by) {
    for (const Field &f : kFields)
        if (!std::strcmp(f.*by, name)) return &f;
    return nullptr;
}

}  // namespace dainode

#endif
