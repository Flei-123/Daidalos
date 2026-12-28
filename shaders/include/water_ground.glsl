// The bed under the water, from the terrain's heightmap: no depth buffer is read.
// Needs include/water.glsl first; W.shallow.w says whether there is one.

layout(set = 1, binding = 2) uniform sampler2D uHeight;

vec2 ground_uv(vec2 xz) {
    return ((xz - W.ground.xy) / W.ground.z + 0.5) / W.ground.w;
}

float ground_height(vec2 xz) {
    return textureLod(uHeight, ground_uv(xz), 0.0).r * W.heights.y + W.heights.x;
}
