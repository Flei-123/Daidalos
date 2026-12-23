#version 450
#extension GL_GOOGLE_include_directive : require
// What the eye or lens does to the light before it is recorded: blur behind the
// focus, and colour vision failing in the dark. Linear light, before tone
// mapping, so a lamp out of focus becomes a bright disc instead of a grey one.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"

layout(set = 1, binding = 0) uniform sampler2D uScene;
layout(set = 1, binding = 1) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = blur radius in pixels, y = focus distance, z = focus range, w = night vision
    vec4 light;      // x = exposure
} P;

layout(location = 0) out vec4 outColor;

float blur_radius(ivec2 pixel) {
    float depth = texelFetch(uDepth, pixel, 0).r;
    if (depth >= SKY_DEPTH) return P.settings.x;
    float away = length(world_at(vec2(pixel) + 0.5, depth, P.view) - F.cam_pos.xyz);
    return clamp((away - P.settings.y) / P.settings.z, 0.0, 1.0) * P.settings.x;
}

vec3 out_of_focus(ivec2 centre) {
    const int TAPS = 20;
    vec3 sum = texelFetch(uScene, centre, 0).rgb;
    float radius = blur_radius(centre);
    if (radius < 0.5) return sum;
    float weights = 1.0;
    float turn = interleaved_noise(vec2(centre)) * 6.2831853;
    ivec2 low = ivec2(P.view.xy), high = ivec2(P.view.xy + P.view.zw) - 1;
    for (int i = 0; i < TAPS; ++i) {
        float reach = sqrt((float(i) + 0.5) / float(TAPS)) * radius;
        float angle = turn + float(i) * 2.39996323;
        ivec2 pixel = clamp(centre + ivec2(round(vec2(cos(angle), sin(angle)) * reach)), low, high);
        // something sharp in front must not smear into the blur around it
        float weight = clamp(blur_radius(pixel) - reach + 1.0, 0.0, 1.0);
        sum += texelFetch(uScene, pixel, 0).rgb * weight;
        weights += weight;
    }
    return sum / weights;
}

// Purkinje shift: rods take over in the dark. They see no colour and are most
// sensitive to blue green.
vec3 dark_adapted(vec3 color, float amount) {
    float luma = dot(color, vec3(0.2126, 0.7152, 0.0722));
    float rods = amount * (1.0 - smoothstep(0.0, 0.22, luma * P.light.x));
    return mix(color, luma * vec3(0.78, 0.94, 1.30), rods * 0.85);
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 color = P.settings.x > 0.0 ? out_of_focus(pixel) : texelFetch(uScene, pixel, 0).rgb;
    if (P.settings.w > 0.0) color = dark_adapted(color, P.settings.w);
    outColor = vec4(color, 1.0);
}
