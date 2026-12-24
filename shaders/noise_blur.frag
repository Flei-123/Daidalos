#version 450
#extension GL_GOOGLE_include_directive : require
// Averages the 4x4 noise pattern of a half size picture (occlusion.frag,
// light_shafts.frag), but only over pixels of the
// same surface, so a chair does not leak its shade onto the wall behind it.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"

layout(set = 1, binding = 0) uniform sampler2D uNoisy;
layout(set = 1, binding = 1) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;
} P;

layout(location = 0) out vec4 outColor;

float distance_at(ivec2 texel) {
    ivec2 pixel = min(texel * 2, textureSize(uDepth, 0) - 1);
    float depth = texelFetch(uDepth, pixel, 0).r;
    return length(world_at(vec2(pixel) + 0.5, depth, P.view) - F.cam_pos.xyz);
}

void main() {
    ivec2 centre = ivec2(gl_FragCoord.xy);
    ivec2 low = ivec2(P.view.xy) / 2, high = ivec2(P.view.xy + P.view.zw - 1.0) / 2;
    float here = distance_at(centre);
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int y = -2; y < 2; ++y)
        for (int x = -2; x < 2; ++x) {
            ivec2 texel = clamp(centre + ivec2(x, y), low, high);
            // 4% of the distance: a floor seen at a shallow angle stays one surface
            float weight = exp(-abs(distance_at(texel) - here) / (here * 0.04)) + 1e-4;
            sum += texelFetch(uNoisy, texel, 0) * weight;
            weights += weight;
        }
    outColor = sum / weights;
}
