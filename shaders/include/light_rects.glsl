// Where on the light map each mesh that has one lies (docs/LIGHTING.md), and how
// bright the lamp groups burn (src/rhi_vulkan_light_groups.hpp).
#ifndef LIGHT_RECTS_GLSL
#define LIGHT_RECTS_GLSL
// page.x = the page; with lamp groups page + 64 * the rectangle's own index, and
// page.y holds the bits of the groups that reach it.
struct LightRect { vec2 scale, offset; vec4 page; };
layout(std430, set = 0, binding = 8) readonly buffer LightRects {
    vec4 factors[8];
    uvec4 layout_of;    // x = groups, y = pages of the plain map
    LightRect rect[];
} gLightRects;
#endif
