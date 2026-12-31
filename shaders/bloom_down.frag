#version 450
#extension GL_GOOGLE_include_directive : require
// Halves the picture in linear light for the next, wider level of the glow
// (src/rhi_vulkan_bloom.cpp). Thirteen samples in five overlapping boxes: four
// alone would make a small moving light pulse.

#include "include/pyramid.glsl"
#include "include/broken_number.glsl"

layout(location = 0) out vec4 outColor;

// Weighed by its brightness, one glittering pixel cannot flash as a large blob.
// One that holds no number would eat the whole picture level by level.
vec4 calm(vec3 c) {
    if (broken_number(c)) return vec4(0.0);
    float weight = P.settings.y > 0.0 ? 1.0 / (1.0 + P.settings.y * max(c.r, max(c.g, c.b))) : 1.0;
    return vec4(c * weight, weight);
}

vec4 box(vec3 a, vec3 b, vec3 c, vec3 d) { return calm((a + b + c + d) * 0.25); }

void main() {
    vec2 at = gl_FragCoord.xy * 2.0;    // the middle of the four source pixels
    vec3 a = source(at + vec2(-2, -2)), b = source(at + vec2(0, -2)), c = source(at + vec2(2, -2));
    vec3 d = source(at + vec2(-2, 0)), e = source(at), f = source(at + vec2(2, 0));
    vec3 g = source(at + vec2(-2, 2)), h = source(at + vec2(0, 2)), i = source(at + vec2(2, 2));
    vec3 j = source(at + vec2(-1, -1)), k = source(at + vec2(1, -1));
    vec3 l = source(at + vec2(-1, 1)), m = source(at + vec2(1, 1));
    vec4 sum = box(j, k, l, m) * 0.5;
    sum += (box(a, b, d, e) + box(b, c, e, f) + box(d, e, g, h) + box(e, f, h, i)) * 0.125;
    outColor = vec4(sum.rgb / max(sum.a, 1e-6), 1.0);
}
