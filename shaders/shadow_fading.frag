#version 450
#extension GL_GOOGLE_include_directive : require
// Casters that give way to another level of detail. The shadow filter averages
// the texels both levels share. The pattern stays from picture to picture, or no
// map with a wood in it could ever be kept (vk_shadow_maps_record).

layout(location = 0) flat in uint vFlags;

#include "include/frame.glsl"
#include "include/fade.glsl"

void main() {
    if (!in_pattern_share(vFlags, fade_pattern(gl_FragCoord.xy, 0.0))) discard;
}
