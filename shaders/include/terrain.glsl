// Terrain data shared by the vertex and fragment stages. Mirrors TerrainUBO in
// src/rhi_vulkan_terrain.cpp.

layout(set = 1, binding = 0) uniform sampler2D uHeight;    // R16, 0..1 of the height range

layout(set = 1, binding = 4) uniform Terrain {
    vec4 origin;       // xyz = world position of sample (0,0), w = metres per sample
    vec4 range;        // x = lowest height, y = height span, z = samples per side, w = finest LOD range
    vec4 layer[4];     // rgb = albedo, w = roughness
    vec4 tiles;        // metres per texture repeat, per layer
    vec4 bumps;        // strength of the normal map, per layer; 0 = it has none
    // include/dai_ground.h
    vec4 rock;         // x = how rugged, y = how dark its clefts are, z = up part of the normal that makes a ledge
    vec4 growth;       // x = share of the ledges that layer 3 covers, y = height up to which
    vec4 snow;         // rgb, w = how much
    vec4 snow_line;    // heights: x = more from here, y = all of it; z = share that lies below
} T;

float terrain_height(vec2 sample_pos) {
    vec2 uv = (sample_pos + 0.5) / T.range.z;
    return textureLod(uHeight, uv, 0.0).r * T.range.y + T.range.x + T.origin.y;
}

vec3 terrain_position(vec2 sample_pos) {
    return vec3(T.origin.x + sample_pos.x * T.origin.w, terrain_height(sample_pos),
                T.origin.z + sample_pos.y * T.origin.w);
}
