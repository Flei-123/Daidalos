// The lamps of the scene, GpuLight in src/rhi_vulkan.hpp. The only place that
// knows how they are laid out and how far they reach.

struct Light {
    vec3 position; float range;
    vec3 color;    float intensity;
    vec3 direction; float cone_scale;     // 1 / (cosine of the full cone - cos_outer)
    float cos_outer; float type;          // area lamps keep their rectangle in the cone: area_lamps.glsl
    float shadow_map;     // 1 + layer of uLampShadow, a point lamp's first of six, 0 = casts no shadow,
                          // below 0 = only rays know it
    float baked;          // 1 = its diffuse light is in the light map
};
const float AREA_LAMP = 2.0, UNMIRRORED_AREA_LAMP = 3.0;   // type; 0 = point, 1 = spot
const int GRID_SIDE = 32, GRID_WORDS = 8;      // LampGrid in src/rhi_vulkan_lamp_grid.hpp
layout(std430, set = 0, binding = 3) readonly buffer Lights {
    vec4 grid;                                          // xy = its corner, zw = cells per metre
    uint reached_by[GRID_SIDE * GRID_SIDE * GRID_WORDS];      // which lamps reach a cell, a bit for each
    Light items[];
} gLights;

// The lamps that may reach a place, by their number:
//   int cell = lamp_cell(at);
//   for (int i = next_lamp(cell, 0); i >= 0; i = next_lamp(cell, i + 1))
int lamp_cell(vec3 at) {
    ivec2 cell = ivec2(floor((at.xz - gLights.grid.xy) * gLights.grid.zw));
    if (any(lessThan(cell, ivec2(0))) || any(greaterThanEqual(cell, ivec2(GRID_SIDE)))) return -1;
    return cell.y * GRID_SIDE + cell.x;
}

int next_lamp(int cell, int from) {
    if (cell < 0) return -1;
    int count = int(F.cascade_split.w + 0.5);
    uint unseen = ~0u << (from & 31);
    for (int word = from >> 5; word * 32 < count; ++word) {
        uint left = gLights.reached_by[cell * GRID_WORDS + word] & unseen;
        if (left != 0u) return word * 32 + findLSB(int(left));
        unseen = ~0u;
    }
    return -1;
}

// Layer of uLampShadow that shows the way to a place. A point lamp stands in a cube, whose
// sides are ordered +x -x +y -y +z -z (fit_point in src/rhi_vulkan_lamp_shadow.cpp).
int lamp_map(Light lg, vec3 to_light) {
    int first = int(lg.shadow_map) - 1;
    if (lg.type > 0.5) return first;
    vec3 way = -to_light, reach = abs(way);
    int axis = reach.x >= reach.y && reach.x >= reach.z ? 0 : reach.y >= reach.z ? 1 : 2;
    return first + 2 * axis + (way[axis] < 0.0 ? 1 : 0);
}

// The light of one lamp at `dist` metres in the direction -to_light, without its
// shadow. Inverse square with a smooth window, so it ends exactly at its range
// instead of being clipped mid gradient.
float lamp_falloff(Light lg, vec3 to_light, float dist) {
    float share = dist / lg.range;
    share *= share;
    float window = max(1.0 - share * share, 0.0);
    if (lg.type > 0.5) window *= clamp((dot(-to_light, lg.direction) - lg.cos_outer) * lg.cone_scale, 0.0, 1.0);
    return window * window;
}

// The same for places that take any lamp for a point, like air and drops. What
// surfaces get of an area lamp is in include/area_lamps.glsl.
float lamp_falloff_in_air(Light lg, vec3 to_light, float dist) {
    if (lg.type < AREA_LAMP) return lamp_falloff(lg, to_light, dist);
    float share = dist / lg.range, window = max(1.0 - share * share * share * share, 0.0);
    return window * window * max(dot(-to_light, lg.direction), 0.0);
}

// Square of the distance within which a lamp stops getting brighter as one comes
// nearer: a point does not, a glowing surface does once it fills the view.
float lamp_width2(Light lg) {
    if (lg.type < AREA_LAMP) return 0.0;
    vec2 half_size = unpackHalf2x16(floatBitsToUint(lg.cos_outer));
    return 4.0 * half_size.x * half_size.y / 3.14159265;
}
