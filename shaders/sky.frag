#version 450
#extension GL_GOOGLE_include_directive : require
// Procedural sky. The view ray is reconstructed from the inverse view
// projection, so looking up actually shows the zenith - a screen space
// gradient would not.

layout(location = 0) in vec2 vNdc;

#include "include/depth.glsl"
#include "include/frame.glsl"
#include "include/sky.glsl"
#include "include/fog.glsl"

const float HORIZON = 2000.0;    // metres of ground fog in front of the sky

layout(location = 0) out vec4 outColor;

void main() {
    vec4 far  = F.invviewproj * vec4(vNdc, FAR_DEPTH, 1.0);
    vec4 near = F.invviewproj * vec4(vNdc, NEAR_DEPTH, 1.0);
    vec3 dir  = normalize(far.xyz / far.w - near.xyz / near.w);

    float clear = exp(-ground_fog_depth(view_begins(F.cam_pos.xyz + dir * HORIZON), dir, HORIZON));
    vec3 sky = sky_radiance(dir);
    if (KEPT_SKY) sky += kept_starlight(dir);
    if (PAINTED_SKY) sky += lightning_bolt(dir);
    outColor = vec4(mix(F.fog_color.rgb, sky, clear), 1.0);
}
