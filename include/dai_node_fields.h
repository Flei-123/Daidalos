/* The fields of the vehicle, wheel, terrain, water, scatter, sky, air, storm, glow and
 * emitter components, listed once: the scene file and the property names of scripts, films and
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
    DAI_FIELD("terrainrockfrom", "terrain.rockFrom", terrain_rock_from, NUMBER),
    DAI_FIELD("terrainrockfull", "terrain.rockFull", terrain_rock_full, NUMBER),
    DAI_FIELD("terrainrelief", "terrain.relief", terrain_relief, NUMBER),
    DAI_FIELD("terrainstains", "terrain.stains", terrain_stains, NUMBER),
    DAI_FIELD("terrainledge", "terrain.ledge", terrain_ledge, NUMBER),
    DAI_FIELD("terraingrowth", "terrain.growth", terrain_growth, NUMBER),
    DAI_FIELD("terraingrowthto", "terrain.growthTo", terrain_growth_to, NUMBER),
    DAI_FIELD("terrainsnow", "terrain.snow", terrain_snow, NUMBER),
    DAI_FIELD("terrainsnowcolor", "terrain.snowColor", terrain_snow_color, VECTOR),
    DAI_FIELD("terrainsnowfrom", "terrain.snowFrom", terrain_snow_from, NUMBER),
    DAI_FIELD("terrainsnowfull", "terrain.snowFull", terrain_snow_full, NUMBER),
    DAI_FIELD("terrainlowsnow", "terrain.lowSnow", terrain_low_snow, NUMBER),

    DAI_FIELD("water", "water.enabled", water, INTEGER),
    DAI_FIELD("watersize", "water.size", water_size, VECTOR),
    DAI_FIELD("watercolor", "water.color", water_color, VECTOR),
    DAI_FIELD("waterdeepcolor", "water.deepColor", water_deep_color, VECTOR),
    DAI_FIELD("waterdeepat", "water.deepAt", water_deep_at, NUMBER),
    DAI_FIELD("watershorefade", "water.shoreFade", water_shore_fade, NUMBER),
    DAI_FIELD("waterwavesize", "water.waveSize", water_wave_size, NUMBER),
    DAI_FIELD("waterwavestrength", "water.waveStrength", water_wave_strength, NUMBER),
    DAI_FIELD("waterflow", "water.flow", water_flow, VECTOR),
    DAI_FIELD("watergusts", "water.gusts", water_gusts, NUMBER),
    DAI_FIELD("waterseaheight", "water.seaHeight", water_sea_height, NUMBER),
    DAI_FIELD("watersealength", "water.seaLength", water_sea_length, NUMBER),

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

    DAI_FIELD("sky", "sky.enabled", sky, INTEGER),
    DAI_FIELD("skysunward", "sky.sunward", sky_sunward, TEXT),
    DAI_FIELD("skyaway", "sky.away", sky_away, TEXT),
    DAI_FIELD("skytoward", "sky.toward", sky_toward, VECTOR),
    DAI_FIELD("skyglowbegins", "sky.glowBegins", sky_glow_begins, NUMBER),
    DAI_FIELD("skyglowfull", "sky.glowFull", sky_glow_full, NUMBER),
    DAI_FIELD("skyclouds", "sky.clouds", sky_clouds, NUMBER),
    DAI_FIELD("skyheaps", "sky.heaps", sky_heaps, NUMBER),
    DAI_FIELD("skycloudlow", "sky.cloudLow", sky_cloud_low, VECTOR),
    DAI_FIELD("skycloudlowup", "sky.cloudLowUp", sky_cloud_low_up, NUMBER),
    DAI_FIELD("skycloudhigh", "sky.cloudHigh", sky_cloud_high, VECTOR),
    DAI_FIELD("skycloudhighup", "sky.cloudHighUp", sky_cloud_high_up, NUMBER),
    DAI_FIELD("skyclouddrift", "sky.cloudDrift", sky_cloud_drift, VECTOR),
    DAI_FIELD("skycloudchange", "sky.cloudChange", sky_cloud_change, NUMBER),
    DAI_FIELD("skystars", "sky.stars", sky_stars, NUMBER),
    DAI_FIELD("skystarsup", "sky.starsUp", sky_stars_up, NUMBER),

    DAI_FIELD("air", "air.enabled", air, INTEGER),
    DAI_FIELD("airhaze", "air.haze", air_haze, NUMBER),
    DAI_FIELD("airhazeheight", "air.hazeHeight", air_haze_height, NUMBER),
    DAI_FIELD("airhazecolor", "air.hazeColor", air_haze_color, VECTOR),
    DAI_FIELD("airsunwardcolor", "air.sunwardColor", air_sunward_color, VECTOR),
    DAI_FIELD("airtoward", "air.toward", air_toward, VECTOR),
    DAI_FIELD("airbanks", "air.banks", air_banks, NUMBER),
    DAI_FIELD("airbanksize", "air.bankSize", air_bank_size, NUMBER),
    DAI_FIELD("airdrift", "air.drift", air_drift, VECTOR),

    DAI_FIELD("storm", "storm.enabled", storm, INTEGER),
    DAI_FIELD("stormstrength", "storm.strength", storm_strength, NUMBER),
    DAI_FIELD("stormwind", "storm.wind", storm_wind, VECTOR),
    DAI_FIELD("stormrain", "storm.rain", storm_rain, NUMBER),
    DAI_FIELD("stormfog", "storm.fog", storm_fog, NUMBER),
    DAI_FIELD("stormlightning", "storm.lightning", storm_lightning, NUMBER),
    DAI_FIELD("stormspray", "storm.spray", storm_spray, NUMBER),
    DAI_FIELD("stormseed", "storm.seed", storm_seed, INTEGER),

    DAI_FIELD("glow", "glow.enabled", glow, INTEGER),
    DAI_FIELD("glowbrightness", "glow.brightness", glow_brightness, NUMBER),
    DAI_FIELD("glowbody", "glow.body", glow_body, VECTOR),
    DAI_FIELD("glowedge", "glow.edge", glow_edge, VECTOR),
    DAI_FIELD("glowreach", "glow.reach", glow_reach, NUMBER),
    DAI_FIELD("glowsheet", "glow.sheet", glow_sheet, NUMBER),
    DAI_FIELD("glowrim", "glow.rim", glow_rim, NUMBER),
    DAI_FIELD("glowfront", "glow.front", glow_front, NUMBER),
    DAI_FIELD("glowback", "glow.back", glow_back, NUMBER),
    DAI_FIELD("glowsize", "glow.size", glow_size, NUMBER),
    DAI_FIELD("glowrange", "glow.range", glow_range, NUMBER),

    DAI_FIELD("emitter", "emitter.enabled", emitter, INTEGER),
    DAI_FIELD("emitterlook", "emitter.look", emitter_look, TEXT),
    DAI_FIELD("emitterbox", "emitter.box", emitter_box, VECTOR),
    DAI_FIELD("emitterrate", "emitter.rate", emitter_rate, NUMBER),
    DAI_FIELD("emitterburst", "emitter.burst", emitter_burst, INTEGER),
    DAI_FIELD("emitterlife", "emitter.life", emitter_life, NUMBER),
    DAI_FIELD("emitterlifejitter", "emitter.lifeJitter", emitter_life_jitter, NUMBER),
    DAI_FIELD("emitterspeed", "emitter.speed", emitter_speed, NUMBER),
    DAI_FIELD("emitterspeedjitter", "emitter.speedJitter", emitter_speed_jitter, NUMBER),
    DAI_FIELD("emitterspread", "emitter.spread", emitter_spread, NUMBER),
    DAI_FIELD("emittergravity", "emitter.gravity", emitter_gravity, NUMBER),
    DAI_FIELD("emitterdrag", "emitter.drag", emitter_drag, NUMBER),
    DAI_FIELD("emitterwind", "emitter.wind", emitter_wind, VECTOR),
    DAI_FIELD("emitterturbulence", "emitter.turbulence", emitter_turbulence, NUMBER),
    DAI_FIELD("emittereddy", "emitter.eddySize", emitter_eddy, NUMBER),
    DAI_FIELD("emittersizestart", "emitter.sizeStart", emitter_size_start, NUMBER),
    DAI_FIELD("emittersizeend", "emitter.sizeEnd", emitter_size_end, NUMBER),
    DAI_FIELD("emittercolorstart", "emitter.colorStart", emitter_color_start, VECTOR),
    DAI_FIELD("emittercolorend", "emitter.colorEnd", emitter_color_end, VECTOR),
    DAI_FIELD("emitteralphastart", "emitter.alphaStart", emitter_alpha_start, NUMBER),
    DAI_FIELD("emitteralphaend", "emitter.alphaEnd", emitter_alpha_end, NUMBER),
    DAI_FIELD("emitterfadein", "emitter.fadeIn", emitter_fade_in, NUMBER),
    DAI_FIELD("emitterglow", "emitter.glow", emitter_glow, NUMBER),
    DAI_FIELD("emitterspin", "emitter.spin", emitter_spin, NUMBER),
    DAI_FIELD("emitterstretch", "emitter.stretch", emitter_stretch, NUMBER),
    DAI_FIELD("emittersoftness", "emitter.softness", emitter_softness, NUMBER),
    DAI_FIELD("emittercollide", "emitter.collide", emitter_collide, INTEGER),
    DAI_FIELD("emitterbounce", "emitter.bounce", emitter_bounce, NUMBER),
    DAI_FIELD("emitterwarmup", "emitter.warmup", emitter_warmup, NUMBER),
    DAI_FIELD("emitterseed", "emitter.seed", emitter_seed, INTEGER),

    DAI_FIELD("screen", "screen.enabled", screen, INTEGER),
    DAI_FIELD("screenmaterial", "screen.material", screen_material, TEXT),
    DAI_FIELD("screensource", "screen.source", screen_source, TEXT),
    DAI_FIELD("screenwidth", "screen.width", screen_width, INTEGER),
    DAI_FIELD("screenheight", "screen.height", screen_height, INTEGER),
    DAI_FIELD("screenfps", "screen.fps", screen_fps, NUMBER),
    DAI_FIELD("screenbrightness", "screen.brightness", screen_brightness, NUMBER),
    DAI_FIELD("screentube", "screen.tube", screen_tube, NUMBER),
    DAI_FIELD("screenbackground", "screen.background", screen_background, VECTOR),

    DAI_FIELD("lflicker", "light.flicker", light_flicker, NUMBER),
    DAI_FIELD("lights", "lights.enabled", lights, INTEGER),
    DAI_FIELD("lightspoints", "lights.points", lights_points, TEXT),
    DAI_FIELD("lightsring", "lights.ring", lights_ring, NUMBER),
    DAI_FIELD("lightssag", "lights.sag", lights_sag, NUMBER),
    DAI_FIELD("lightsspacing", "lights.spacing", lights_spacing, NUMBER),
    DAI_FIELD("lightssize", "lights.size", lights_size, NUMBER),
    DAI_FIELD("lightscolor", "lights.color", lights_color, VECTOR),
    DAI_FIELD("lightsbrightness", "lights.brightness", lights_brightness, NUMBER),
    DAI_FIELD("lightsbroken", "lights.broken", lights_broken, NUMBER),
    DAI_FIELD("lightsflicker", "lights.flicker", lights_flicker, NUMBER),
    DAI_FIELD("lightslit", "lights.lit", lights_lit, NUMBER),
    DAI_FIELD("lightslamps", "lights.lamps", lights_lamps, INTEGER),
    DAI_FIELD("lightsrange", "lights.range", lights_range, NUMBER),
    DAI_FIELD("dirt", "dirt.enabled", dirt, INTEGER),
    DAI_FIELD("dirtpoints", "dirt.points", dirt_points, TEXT),
    DAI_FIELD("dirtsize", "dirt.size", dirt_size, VECTOR),
    DAI_FIELD("dirtwidth", "dirt.width", dirt_width, NUMBER),
    DAI_FIELD("dirtmud", "dirt.mud", dirt_mud, NUMBER),
    DAI_FIELD("dirtpuddles", "dirt.puddles", dirt_puddles, NUMBER),
    DAI_FIELD("dirtruts", "dirt.ruts", dirt_ruts, NUMBER),
    DAI_FIELD("dirtsnow", "dirt.snow", dirt_snow, NUMBER),
    DAI_FIELD("dirtlitter", "dirt.litter", dirt_litter, NUMBER),
    DAI_FIELD("dirtseed", "dirt.seed", dirt_seed, INTEGER),
    DAI_FIELD("swarm", "swarm.enabled", swarm, INTEGER),
    DAI_FIELD("swarmcount", "swarm.count", swarm_count, INTEGER),
    DAI_FIELD("swarmtarget", "swarm.target", swarm_target, TEXT),
    DAI_FIELD("swarmarea", "swarm.area", swarm_area, VECTOR),
    DAI_FIELD("swarmspeed", "swarm.speed", swarm_speed, NUMBER),
    DAI_FIELD("swarmspacing", "swarm.spacing", swarm_spacing, NUMBER),
    DAI_FIELD("swarmstop", "swarm.stop", swarm_stop, NUMBER),
    DAI_FIELD("swarmclip", "swarm.clip", swarm_clip, TEXT),
    DAI_FIELD("swarmidle", "swarm.idle", swarm_idle, TEXT),
    DAI_FIELD("swarmseed", "swarm.seed", swarm_seed, INTEGER),
    DAI_FIELD("touchmaterial", "touch.material", touch_material, TEXT),
    DAI_FIELD("touchsound", "touch.sound", touch_sound, NUMBER),
    DAI_FIELD("toucheffect", "touch.effect", touch_effect, NUMBER),
    DAI_FIELD("reverb", "reverb.enabled", reverb, INTEGER),
    DAI_FIELD("reverbsize", "reverb.size", reverb_size, VECTOR),
    DAI_FIELD("reverbdecay", "reverb.decay", reverb_decay, NUMBER),
    DAI_FIELD("reverblevel", "reverb.level", reverb_level, NUMBER),
    DAI_FIELD("reverbfade", "reverb.fade", reverb_fade, NUMBER),
    DAI_FIELD("lshadow", "light.shadow", light_shadow, INTEGER),
    DAI_FIELD("camshift", "camera.shift", camera_shift, NUMBER),
    DAI_FIELD("float", "float.enabled", float_enabled, INTEGER),
    DAI_FIELD("floatbuoyancy", "float.buoyancy", float_buoyancy, NUMBER),
    DAI_FIELD("floatdamping", "float.damping", float_damping, NUMBER),
    DAI_FIELD("floatdraft", "float.draft", float_draft, NUMBER),
    DAI_FIELD("powerfrom", "power.from", power_from, TEXT),
    DAI_FIELD("powersupply", "power.supply", power_supply, NUMBER),
    DAI_FIELD("powerfuse", "power.fuse", power_fuse, NUMBER),
    DAI_FIELD("powerload", "power.load", power_load, NUMBER),
    DAI_FIELD("poweroff", "power.off", power_off, INTEGER),
    DAI_FIELD("powerbattery", "power.battery", power_battery, NUMBER),
    DAI_FIELD("poweremergency", "power.emergency", power_emergency, INTEGER),
    DAI_FIELD("powerdelay", "power.delay", power_delay, NUMBER),
    DAI_FIELD("powerstart", "power.start", power_start, NUMBER),
    DAI_FIELD("lgroup", "light.group", light_group, TEXT),
    DAI_FIELD("lpattern", "light.pattern", light_pattern, NUMBER),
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
