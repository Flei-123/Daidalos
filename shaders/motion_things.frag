#version 450
#extension GL_GOOGLE_include_directive : require
// The way of what moves by itself, where the picture shows it.

#include "include/frame.glsl"
#include "include/motion.glsl"

layout(set = 1, binding = 1) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // as in motion_camera.frag
} P;

layout(location = 0) in vec4 vNow;
layout(location = 1) in vec4 vBefore;
layout(location = 0) out vec2 outWay;

const float ROUNDING = 1e-6;

void main() {
    // Something else is before it, or it has a hole here.
    if (gl_FragCoord.z > texelFetch(uDepth, ivec2(gl_FragCoord.xy), 0).r + fwidth(gl_FragCoord.z) + ROUNDING) discard;
    outWay = way_between(vBefore, vNow, P.view.zw, P.settings.x, P.settings.y);
}
