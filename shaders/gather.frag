#version 450
#extension GL_GOOGLE_include_directive : require
// One of the many frames of a picture: its light joins the sum
// (src/rhi_vulkan_gather.cpp).
//
// A lamp a hundred times brighter than white, seen by one frame in sixteen, still
// comes out white: right for the streak of a moving light, but the edge of a resting
// one would be stairs again. So the alpha sums the light with such a pixel held at
// white, for the picture; the colours keep all of it, for the glow.

#include "include/gathered.glsl"
#include "include/broken_number.glsl"

layout(set = 1, binding = 0) uniform sampler2D uScene;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = share of this frame, y = brightest light that counts in full
} P;

layout(location = 0) out vec4 outSum;

void main() {
    vec3 light = texelFetch(uScene, ivec2(gl_FragCoord.xy), 0).rgb;
    // one pixel that holds no number, in one of the frames, would be a hole in the picture
    if (broken_number(light)) light = vec3(0.0);
    float held = min(1.0, P.settings.y / max(max(light.r, max(light.g, light.b)), 1e-6));
    outSum = vec4(light, amount_of(light) * held) * P.settings.x;
}
