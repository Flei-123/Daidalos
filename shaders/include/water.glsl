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
} W;
