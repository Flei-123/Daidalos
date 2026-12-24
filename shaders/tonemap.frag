#version 450
#extension GL_GOOGLE_include_directive : require
// The ONLY tone mapping in the engine: exposure, ACES, gamma. Everything before
// this pass works in linear scene light; everything after it (lines, UI, post
// chain) works in display colours. vk_display_to_scene() in
// src/rhi_vulkan_output.cpp is the exact inverse - change both together.

#include "include/noise.glsl"

layout(set = 0, binding = 0) uniform sampler2D uScene;
layout(set = 0, binding = 1) uniform sampler2D uBloom;      // half the size

layout(push_constant) uniform Push {
    float exposure;
    float passthrough;
    float bloom;
    float moment;    // see dai_render_moment(), 0 = none
} P;

layout(location = 0) out vec4 outColor;

vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

const float SHARPEN = 0.5;

// Fetching a history between two pixels while the camera moves costs fine
// texture detail. Added on the way to the screen only: in the history itself
// the sharpening would feed on itself. Never past what is there: no halos.
vec3 sharpened(vec3 c, ivec2 at) {
    vec3 sum = vec3(0.0), low = c, high = c;
    for (int i = 0; i < 4; ++i) {
        ivec2 step = ivec2(i < 2 ? i * 2 - 1 : 0, i < 2 ? 0 : i * 2 - 5);
        vec3 beside = texelFetch(uScene, clamp(at + step, ivec2(0), textureSize(uScene, 0) - 1), 0).rgb;
        sum += beside; low = min(low, beside); high = max(high, beside);
    }
    return clamp(c + (c - sum * 0.25) * SHARPEN, low, high);
}

void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    vec3 scene = texelFetch(uScene, at, 0).rgb;
    if (P.passthrough > 0.5) {
        outColor = vec4(P.passthrough > 1.5 ? sharpened(scene, at) : scene, 1.0);
        return;
    }
    if (P.bloom > 0.0) {
        // mixed, not added: scattered light is missing where it came from
        vec2 uv = gl_FragCoord.xy * 0.5 / vec2(textureSize(uBloom, 0));
        scene = mix(scene, texture(uBloom, uv).rgb, P.bloom);
    }
    vec3 shown = pow(aces(scene * P.exposure), vec3(1.0 / 2.2));
    // The host averages many of these: noise as large as one step of the target
    // turns the rounding to 8 bits, seen as bands in the dark, into finer steps.
    if (P.moment > 0.0) shown += (interleaved_noise(gl_FragCoord.xy + NOISE_PER_PICTURE * P.moment) - 0.5) / 255.0;
    outColor = vec4(shown, 1.0);
}
