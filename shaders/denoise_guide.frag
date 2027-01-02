#version 450
#extension GL_GOOGLE_include_directive : require
// What the filter of a gathered picture goes by (denoise.frag): how bright each
// pixel looks, and how far its mean over the frames may still be from right.
// Both in square roots of exposed light, where noise looks about as strong in the
// dark as in the light.

#include "include/gathered.glsl"

layout(set = 1, binding = 0) uniform sampler2D uSum;        // gather.frag, the picture as it is
layout(set = 1, binding = 1) uniform sampler2D uRoots;      // gather_spread.frag

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = frames gathered, y = exposure
} P;

layout(location = 0) out vec4 outGuide;     // rgb = what is seen, a = variance of its mean

const int REACH = 4;                        // pixels to each side whose guesses count

// What changes with the shift of the frames is an edge or print inside the
// pixel, not noise: taken out as the slope of a fit, which leaves as many values
// to judge by as there are frames less three.
float variance_at(ivec2 at) {
    vec4 kept = texelFetch(uRoots, at, 0);         // mean root, its slope each way, mean square
    float spread = max(kept.a - dot(kept.rgb, kept.rgb), 0.0);
    return spread * P.settings.y / (P.settings.x - 3.0);
}

void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    ivec2 first = ivec2(P.view.xy), last = ivec2(P.view.xy + P.view.zw) - 1;
    // A few frames guess their spread badly. Where only some pixels were hit by a
    // bright ray, the others look certain of their dark: weighing each guess by
    // itself gives them the noise level of those around that were hit.
    float sum = 0.0, squares = 0.0;
    for (int y = -REACH; y <= REACH; ++y)
        for (int x = -REACH; x <= REACH; ++x) {
            float variance = variance_at(clamp(at + ivec2(x, y), first, last));
            sum += variance;
            squares += variance * variance;
        }
    vec3 seen = held_light(texelFetch(uSum, at, 0));
    outGuide = vec4(sqrt(max(seen, 0.0) * P.settings.y), squares / max(sum, 1e-12));
}
