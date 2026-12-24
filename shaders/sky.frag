#version 450
#extension GL_GOOGLE_include_directive : require
// Procedural sky. The view ray is reconstructed from the inverse view
// projection, so looking up actually shows the zenith - a screen space
// gradient would not.

layout(location = 0) in vec2 vNdc;

#include "include/frame.glsl"
#include "include/sky.glsl"
#include "include/fog.glsl"

const float HORIZON = 2000.0;    // metres of ground fog in front of the sky

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outSurface;   // see include/surface_target.glsl

void main() {
    vec4 far  = F.invviewproj * vec4(vNdc, 1.0, 1.0);
    vec4 near = F.invviewproj * vec4(vNdc, 0.0, 1.0);
    vec3 dir  = normalize(far.xyz / far.w - near.xyz / near.w);

    outSurface = vec4(0.5, 0.5, 0.5, 1.0);
    outColor = vec4(mix(F.fog_color.rgb, sky_radiance(dir), exp(-ground_fog_depth(dir, HORIZON))), 1.0);
}
