#version 450
#extension GL_GOOGLE_include_directive : require
// Lays contact occlusion and light shafts over the lit scene, in linear light. Each part is skipped when its setting is 0.
//
// The scene is shaded in one forward pass, so occlusion cannot be taken from
// the indirect light alone; it darkens the whole surface and is faded out where
// fog has already replaced it.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"
#include "include/fog.glsl"

layout(set = 1, binding = 0) uniform sampler2D uScene;
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(set = 1, binding = 2) uniform sampler2D uOcclusion;   // half size
layout(set = 1, binding = 3) uniform sampler2D uShafts;      // half size

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = occlusion strength, y = 1 with light shafts
} P;

layout(location = 0) out vec4 outColor;

// The four nearest half size texels, weighted by how well their depth fits:
// rgb = light shafts, a = occlusion.
vec4 half_size_at(vec2 pixel, float here) {
    vec2 at = pixel * 0.5 - 0.5;
    ivec2 base = ivec2(floor(at));
    vec2 f = fract(at);
    ivec2 low = ivec2(P.view.xy) / 2, high = ivec2(P.view.xy + P.view.zw - 1.0) / 2;
    vec4 sum = vec4(0.0);
    float weights = 0.0;
    for (int i = 0; i < 4; ++i) {
        ivec2 corner = ivec2(i & 1, i >> 1);
        ivec2 texel = clamp(base + corner, low, high);
        ivec2 full = min(texel * 2, textureSize(uDepth, 0) - 1);
        float there = length(world_at(vec2(full) + 0.5, texelFetch(uDepth, full, 0).r, P.view) - F.cam_pos.xyz);
        vec2 near = mix(1.0 - f, f, vec2(corner));
        float weight = (near.x * near.y + 0.01) * (exp(-abs(there - here) / (here * 0.02)) + 1e-4);
        sum += vec4(texelFetch(uShafts, texel, 0).rgb, texelFetch(uOcclusion, texel, 0).r) * weight;
        weights += weight;
    }
    return sum / weights;
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 color = texelFetch(uScene, pixel, 0).rgb;
    float depth = texelFetch(uDepth, pixel, 0).r;
    vec3 at = world_at(gl_FragCoord.xy, depth, P.view);
    float away = length(at - F.cam_pos.xyz);
    bool sky = depth >= SKY_DEPTH;
    float arrives = sky ? 0.0 : clear_air(F.cam_pos.xyz, (at - F.cam_pos.xyz) / away, away);
    vec4 half_size = half_size_at(gl_FragCoord.xy, away);

    if (P.settings.x > 0.0 && !sky) color *= mix(1.0, pow(half_size.a, P.settings.x), arrives);
    if (P.settings.y > 0.0) color += half_size.rgb;
    outColor = vec4(color, 1.0);
}
