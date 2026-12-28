#version 450
#extension GL_GOOGLE_include_directive : require
// Light of the sun and the lamps that the air throws towards the camera, at half
// size. What the air takes away, and the ambient light in it, is apply_fog().

#include "include/frame.glsl"
#include "include/screen_effect.glsl"
#include "include/lighting.glsl"
#include "include/air_light.glsl"

layout(set = 1, binding = 0) uniform sampler2D uDepth;

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = strength, y = number of the averaged picture
} P;

layout(location = 0) out vec4 outColor;

void main() {
    vec2 pixel = min(floor(gl_FragCoord.xy) * 2.0, vec2(textureSize(uDepth, 0) - 1)) + 0.5;
    float depth = texelFetch(uDepth, ivec2(pixel), 0).r;
    vec3 dir = -view_direction(pixel, P.view);
    float metres = length(world_at(pixel, depth, P.view) - F.cam_pos.xyz);
    float noise = interleaved_noise(gl_FragCoord.xy + NOISE_PER_PICTURE * P.settings.y);
    vec3 light = sun_shafts(F.cam_pos.xyz, dir, metres, noise) * SHARE_OF_ALL_DIRECTIONS
               + lamps_in_air(F.cam_pos.xyz, dir, metres, noise, LAMP_STEPS);
    outColor = vec4(light * P.settings.x, 1.0);
}
