#version 450
#extension GL_GOOGLE_include_directive : require
// The way of every pixel since the last frame as far as the camera makes it move.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"
#include "include/motion.glsl"

layout(set = 1, binding = 1) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = share of the way that counts, y = longest one in pixels
} P;

layout(location = 0) out vec2 outWay;

void main() {
    vec4 world = vec4(world_at(gl_FragCoord.xy, texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r, P.view), 1.0);
    outWay = way_between(F.seen_before * world, F.seen_now * world, P.view.zw, P.settings.x, P.settings.y);
}
