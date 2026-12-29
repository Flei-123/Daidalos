#version 450
#extension GL_GOOGLE_include_directive : require
// The ONLY tone mapping in the engine: exposure, curve, gamma. Everything before
// this pass works in linear scene light; everything after it (lines, UI, post
// chain) works in display colours.

#include "include/gathered.glsl"
#include "include/noise.glsl"
#include "include/tone_curve.glsl"

layout(set = 0, binding = 0) uniform sampler2D uScene;
layout(set = 0, binding = 1) uniform sampler2D uBloom;      // half the size

layout(constant_id = 1) const bool RAYS = false;            // as ScenePassBits has it

layout(push_constant) uniform Push {
    float exposure;
    float passthrough;
    float bloom;
    float gathered;  // 1 = the scene is the sum of many frames
    float curve;     // dai_tone_curve
    float halation;
} P;

layout(location = 0) out vec4 outColor;

const float SHARPEN = 0.5;
// Light that went through all layers of a film comes back from its base: most of it
// reaches the red layer, little the green one above, hardly any the blue one.
const vec3 HALATION = vec3(3.0, 0.8, 0.1);      // times what the lens scatters

// Fetching a history between two pixels while the camera moves costs fine
// texture detail. Added on the way to the screen only: in the history itself
// the sharpening would feed on itself. Never past what is there: no halos.
vec3 sharpened(vec3 c, ivec2 at) {
    vec3 sum = vec3(0.0), low = c, high = c;
    for (int i = 0; i < 4; ++i) {
        ivec2 step = ivec2(i < 2 ? i * 2 - 1 : 0, i < 2 ? 0 : i * 2 - 5);
        vec3 beside = texelFetch(uScene, clamp(at + step, ivec2(0), textureSize(uScene, 0) - 1), 0).rgb;
        sum += beside; low = min(low, beside); high = max(high, beside);
    }
    return clamp(c + (c - sum * 0.25) * SHARPEN, low, high);
}

vec3 scene_at(ivec2 at) {
    vec4 stored = texelFetch(uScene, clamp(at, ivec2(0), textureSize(uScene, 0) - 1), 0);
    return P.gathered > 0.5 ? held_light(stored) : stored.rgb;
}

const float SPARK = 0.1;        // light after exposure below which a lone pixel may stay

float brightness(vec3 c) { return max(c.r, max(c.g, c.b)); }

// One ray in hundreds that meets a lamp leaves a glaring dot, and no average a
// game or a film can afford wears it away. So a pixel gets no brighter than the
// brightest beside it. Where many rays find light the next one is as bright, and
// nothing changes.
vec3 without_spark(vec3 c, ivec2 at) {
    float limit = SPARK / P.exposure, now = brightness(c);
    if (now <= limit) return c;
    for (int i = 0; i < 9; ++i) {
        if (i != 4) limit = max(limit, brightness(scene_at(at + ivec2(i % 3 - 1, i / 3 - 1))));
    }
    return c * min(limit / now, 1.0);
}

void main() {
    ivec2 at = ivec2(gl_FragCoord.xy);
    vec3 scene = scene_at(at);
    if (P.passthrough > 0.5) {
        outColor = vec4(P.passthrough > 1.5 ? sharpened(scene, at) : scene, 1.0);
        return;
    }
    if (RAYS) scene = without_spark(scene, at);
    if (P.bloom > 0.0) {
        // mixed, not added: scattered light is missing where it came from
        vec2 uv = gl_FragCoord.xy * 0.5 / vec2(textureSize(uBloom, 0));
        scene = mix(scene, texture(uBloom, uv).rgb, min(P.bloom * (1.0 + P.halation * HALATION), 1.0));
    }
    vec3 shown = shown_by_curve(P.curve, scene * P.exposure);
    // The sum of many frames has no noise of its own left to hide the rounding to 8
    // bits: as large as one step of them, this turns bands in the dark into fine grain.
    if (P.gathered > 0.5) shown += (interleaved_noise(gl_FragCoord.xy) - 0.5) / 255.0;
    outColor = vec4(shown, 1.0);
}
