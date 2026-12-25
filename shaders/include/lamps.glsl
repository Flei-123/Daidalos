// The lamps of the scene, GpuLight in src/rhi_vulkan.hpp. The only place that
// knows how they are laid out and how far they reach.

struct Light {
    vec3 position; float range;
    vec3 color;    float intensity;
    vec3 direction; float cone_scale;     // 1 / (cosine of the full cone - cos_outer)
    float cos_outer; float type;
    float shadow_map;     // 1 + layer of uSpotShadow, 0 = casts no shadow, below 0 = only rays know it
    float baked;          // 1 = its diffuse light is in the light map
    vec3 right; float half_width;       // area lamps only; there cone_scale = 1 when surfaces reflect the lamp
    vec3 up;    float half_height;
};
const float AREA_LAMP = 2.0;    // type; 0 = point, 1 = spot
layout(std430, set = 0, binding = 3) readonly buffer Lights { Light items[]; } gLights;

// The light of one lamp at `dist` metres in the direction -to_light, without its
// shadow. Inverse square with a smooth window, so it ends exactly at its range
// instead of being clipped mid gradient.
float lamp_falloff(Light lg, vec3 to_light, float dist) {
    float share = dist / lg.range;
    share *= share;
    float window = max(1.0 - share * share, 0.0);
    // seen from far enough away to pass for a point; include/area_lamps.glsl is exact
    if (lg.type == AREA_LAMP) return window * window * max(dot(-to_light, lg.direction), 0.0);
    if (lg.type > 0.5) window *= clamp((dot(-to_light, lg.direction) - lg.cos_outer) * lg.cone_scale, 0.0, 1.0);
    return window * window;
}
