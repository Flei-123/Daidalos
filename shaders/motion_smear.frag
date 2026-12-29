#version 450
#extension GL_GOOGLE_include_directive : require
// What moves while the shutter is open is smeared along its way, also over what rests
// beside it. (After J. Jimenez, "Next Generation Post Processing in Call of Duty: Advanced
// Warfare", and J.-P. Guertin et al., "A Fast and Stable Feature-Aware Motion Blur Filter")

#include "include/frame.glsl"
#include "include/screen_effect.glsl"

layout(set = 1, binding = 0) uniform sampler2D uScene;
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(set = 1, binding = 2) uniform sampler2D uWays;
layout(set = 1, binding = 3) uniform sampler2D uLongest;    // around each tile

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = side of a tile in pixels, y = which of the noise patterns to use
} P;

layout(location = 0) out vec4 outColor;

const int TAPS = 12;             // of a frame alone
const float TAP_APART = 4.0;    // pixels between two of them, where that needs fewer
const float APART = 0.05;       // of its distance something has to be nearer to lie wholly before the other

// Along the view. An orthographic one has no eye to measure from: there it is only an order.
float distance_at(ivec2 pixel) {
    float depth = texelFetch(uDepth, pixel, 0).r;
    float by_depth = F.invviewproj[2][3];
    return by_depth == 0.0 ? 1.0 + depth : 1.0 / max(by_depth * depth + F.invviewproj[3][3], 1e-9);
}

float lies_before(float a, float b) { return clamp(0.5 + 0.5 * (b - a) / (APART * min(a, b)), 0.0, 1.0); }
float covers(float reach, float away) { return clamp(reach - away + 1.0, 0.0, 1.0); }

// Now and then the tile beside its own, so that no edge between two shows.
ivec2 tile_of(ivec2 pixel, float noise) {
    vec2 aside = (vec2(noise, fract(noise * 7.13)) - 0.5) * 0.5;
    return clamp(ivec2(floor((vec2(pixel) + 0.5) / P.settings.x + aside)), ivec2(0), textureSize(uLongest, 0) - 1);
}

ivec2 inside(ivec2 pixel) { return clamp(pixel, ivec2(P.view.xy), ivec2(P.view.xy + P.view.zw) - 1); }

void main() {
    ivec2 centre = ivec2(gl_FragCoord.xy);
    vec3 own = texelFetch(uScene, centre, 0).rgb;
    float noise = interleaved_noise(gl_FragCoord.xy + NOISE_PER_PICTURE * P.settings.y);
    vec2 longest = texelFetch(uLongest, tile_of(centre, noise), 0).xy;
    outColor = vec4(own, 1.0);
    if (dot(longest, longest) < 1.0) return;        // not even a pixel
    vec2 way = texelFetch(uWays, centre, 0).xy;
    float here = distance_at(centre), reach = length(way) * 0.5;
    // two things may cross: half of the looks go along the pixel's own way
    vec2 other = reach > 0.5 ? way : longest;
    int taps = clamp(2 * int(ceil(length(longest) / (2.0 * TAP_APART))), samples_here(TAPS, 4), TAPS);
    vec3 sum = vec3(0.0);
    float weights = 0.0;
    for (int i = 0; i < taps; ++i) {
        vec2 aside = ((i & 1) == 0 ? longest : other) * ((float(i) + noise) / float(taps) - 0.5);
        ivec2 pixel = inside(centre + ivec2(round(aside)));
        // What lies before this pixel covers it as far as it moves itself; what lies behind
        // shows as far as this one moves out of its way.
        float before = lies_before(distance_at(pixel), here), away = length(aside);
        float weight = mix(covers(reach, away), covers(length(texelFetch(uWays, pixel, 0).xy) * 0.5, away), before);
        sum += texelFetch(uScene, pixel, 0).rgb * weight;
        weights += weight;
    }
    outColor.rgb = (sum + own * (float(taps) - weights)) / float(taps);
}
