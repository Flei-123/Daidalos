// The lamps of the scene, GpuLight in src/rhi_vulkan.hpp. The only place that
// knows how they are laid out and how far they reach.

struct Light {
    vec3 position; float range;
    vec3 color;    float intensity;
    vec3 direction; float cone_scale;     // 1 / (cosine of the full cone - cos_outer)
    float cos_outer; float type;          // area lamps keep their rectangle in the cone: area_lamps.glsl
    float shadow_map;     // 1 + layer of uSpotShadow, 0 = casts no shadow, below 0 = only rays know it
    float baked;          // 1 = its diffuse light is in the light map
};
const float AREA_LAMP = 2.0, UNMIRRORED_AREA_LAMP = 3.0;   // type; 0 = point, 1 = spot
layout(std430, set = 0, binding = 3) readonly buffer Lights { Light items[]; } gLights;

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
