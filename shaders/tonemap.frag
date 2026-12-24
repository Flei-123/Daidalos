#version 450
// The ONLY tone mapping in the engine: exposure, ACES, gamma. Everything before
// this pass works in linear scene light; everything after it (lines, UI, post
// chain) works in display colours. vk_display_to_scene() in
// src/rhi_vulkan_output.cpp is the exact inverse - change both together.

layout(set = 0, binding = 0) uniform sampler2D uScene;
layout(set = 0, binding = 1) uniform sampler2D uBloom;      // half the size

layout(push_constant) uniform Push {
    float exposure;
    float passthrough;
    float bloom;
} P;

layout(location = 0) out vec4 outColor;

vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 scene = texelFetch(uScene, ivec2(gl_FragCoord.xy), 0).rgb;
    if (P.passthrough > 0.5) { outColor = vec4(scene, 1.0); return; }
    if (P.bloom > 0.0) {
        // mixed, not added: scattered light is missing where it came from
        vec2 uv = gl_FragCoord.xy * 0.5 / vec2(textureSize(uBloom, 0));
        scene = mix(scene, texture(uBloom, uv).rgb, P.bloom);
    }
    outColor = vec4(pow(aces(scene * P.exposure), vec3(1.0 / 2.2)), 1.0);
}
