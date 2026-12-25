// Where on the light map each mesh that has one lies (docs/LIGHTING.md).
struct LightRect { vec2 scale, offset; vec4 page; };
layout(std430, set = 0, binding = 8) readonly buffer LightRects { LightRect rect[]; } gLightRects;
