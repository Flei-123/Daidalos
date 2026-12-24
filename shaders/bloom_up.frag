#version 450
#extension GL_GOOGLE_include_directive : require
// Lays the wider glow of the level below over this one (src/rhi_vulkan_bloom.cpp).

#include "include/pyramid.glsl"

layout(set = 1, binding = 1) uniform sampler2D uSharp;   // same size as the target

layout(location = 0) out vec4 outColor;

void main() {
    vec2 at = gl_FragCoord.xy * 0.5;
    vec3 wide = source(at) * 4.0;
    wide += (source(at + vec2(-1, 0)) + source(at + vec2(1, 0)) + source(at + vec2(0, -1)) + source(at + vec2(0, 1))) * 2.0;
    wide += source(at + vec2(-1, -1)) + source(at + vec2(1, -1)) + source(at + vec2(-1, 1)) + source(at + vec2(1, 1));
    vec3 sharp = texelFetch(uSharp, ivec2(gl_FragCoord.xy), 0).rgb;
    outColor = vec4(mix(sharp, wide / 16.0, P.settings.z), 1.0);
}
