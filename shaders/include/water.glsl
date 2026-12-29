// Water values shared by both stages. Mirrors WaterUBO in
// src/rhi_vulkan_water.cpp.

layout(set = 1, binding = 4) uniform Water {
    vec4 extent;      // min x, min z, max x, max z
    vec4 surface;     // level, deep_at, shore_fade, ripple repeats per metre
    vec4 motion;      // uv drift x, z, ripple strength
    vec4 shallow;     // rgb, w = 1 when a terrain is underneath
    vec4 deep;
    vec4 ground;      // terrain origin x, z, metres per sample, samples per side
    vec4 heights;     // lowest, span
    vec4 layer[4];    // terrain layer albedo
    // read with FINE_WATER only
    mat4 mirror;      // world -> the mirrored picture
    vec4 pane;        // where the view lies in it: corner and size, 0..1
    vec4 waves;       // xy = way they travel, z = their length over that of their crests, w = how much gusts matter
    vec4 drift;       // xy = metres the wind has moved them, z = seconds, w = 1 with a normal map from the host
    // read by a sea only (include/sea.glsl), see SeaValues in src/rhi_vulkan_sea.hpp
    vec4 sea;         // height of its waves, 0..1 how easily they foam, 1 / depth that calms them, share of the mirror
    vec4 sea_tile[3]; // cosine and sine of its turn, 1 / metres, points per metre
    vec4 room_count;  // x = rooms, where this water is not (include/water_rooms.glsl)
    vec4 room_lo[16];
    vec4 room_hi[16];
} W;
