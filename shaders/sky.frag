#version 450
#extension GL_GOOGLE_include_directive : require
// Procedural sky. The view ray is reconstructed from the inverse view
// projection, so looking up actually shows the zenith - a screen space
// gradient would not.

layout(location = 0) in vec2 vNdc;

#include "include/frame.glsl"

layout(location = 0) out vec4 outColor;

void main() {
    vec4 far  = F.invviewproj * vec4(vNdc, 1.0, 1.0);
    vec4 near = F.invviewproj * vec4(vNdc, 0.0, 1.0);
    vec3 dir  = normalize(far.xyz / far.w - near.xyz / near.w);

    float up = dir.y;
    vec3 zenith  = F.sky_color.rgb;
    vec3 horizon = F.fog_color.rgb;
    vec3 below   = F.ground_color.rgb;

    vec3 c;
    if (up >= 0.0) c = mix(horizon, zenith, pow(clamp(up, 0.0, 1.0), 0.55));
    else           c = mix(horizon, below,  pow(clamp(-up, 0.0, 1.0), 0.35));

    // sun disc plus a soft glow, only if the sun is above the horizon
    float sd = max(dot(dir, normalize(F.sun_dir.xyz)), 0.0);
    c += F.sun_color.rgb * (pow(sd, 900.0) * 6.0 + pow(sd, 24.0) * 0.25) * F.sun_dir.w;

    outColor = vec4(c, 1.0);
}
