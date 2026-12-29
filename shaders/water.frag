#version 460
#extension GL_GOOGLE_include_directive : require
// Fresnel blend between the water's own colour and what it mirrors. With
// FINE_WATER it shows the mirrored pass, broken up by waves (include/waves.glsl,
// include/water_mirror.glsl); without, two scrolling maps and the sky. With SEA
// waves have moved the surface, which is lit by include/sea_light.glsl.

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec2 vRest;

#include "include/frame.glsl"
#include "include/lighting.glsl"
#include "include/sky.glsl"
#include "include/water.glsl"
#include "include/water_rooms.glsl"

layout(set = 1, binding = 0) uniform sampler2D uRipples;
layout(set = 1, binding = 3) uniform sampler2D uWeights;

layout(constant_id = 13) const bool FINE_WATER = false;     // set per pipeline, see ScenePassBits
layout(constant_id = 21) const bool SEA = false;

#include "include/water_ground.glsl"
#include "include/air_light.glsl"
#include "include/waves.glsl"
#include "include/water_mirror.glsl"
#include "include/sea.glsl"
#include "include/sea_light.glsl"

layout(location = 0) out vec4 outColor;

vec2 mapped_slope(float distance_to_eye) {
    vec2 uv = vWorld.xz * W.surface.w;
    vec2 a = texture(uRipples, uv + W.motion.xy).xy * 2.0 - 1.0;
    // motion is kept modulo one repeat, so only whole multiples of it may be used
    vec2 b = texture(uRipples, uv.yx * 0.43 - W.motion.xy + 0.37).xy * 2.0 - 1.0;
    // ripples smaller than a pixel only sparkle: calm them with distance
    float strength = W.motion.z / (1.0 + distance_to_eye * 0.012);
    return (a + b) * strength;
}

vec3 ripple_normal(vec2 slope) { return normalize(vec3(slope.x, 1.0, slope.y)); }

// What the terrain looks like where a mirrored ray meets it.
vec3 ground_radiance(vec3 at) {
    float e = W.ground.z * 2.0;
    vec3 n = normalize(vec3(ground_height(at.xz - vec2(e, 0.0)) - ground_height(at.xz + vec2(e, 0.0)), 2.0 * e,
                            ground_height(at.xz - vec2(0.0, e)) - ground_height(at.xz + vec2(0.0, e))));
    vec4 w = textureLod(uWeights, ground_uv(at.xz), 0.0);
    vec3 albedo = (W.layer[0].rgb * w.x + W.layer[1].rgb * w.y + W.layer[2].rgb * w.z + W.layer[3].rgb * w.w)
                  / max(w.x + w.y + w.z + w.w, 1e-3);
    vec3 sun = F.sun_color.rgb * F.sun_dir.w * max(dot(n, normalize(F.sun_dir.xyz)), 0.0);
    vec3 ambient = mix(F.ground_color.rgb, F.sky_color.rgb, n.y * 0.5 + 0.5) * F.sky_color.w;
    return albedo * (sun + ambient);
}

// Sky, or the terrain's silhouette when the ray runs into it. The steps grow,
// so the near bank stays sharp and the far wall is still reached.
vec3 march_reflection(vec3 dir) {
    int steps = int(F.quality.y);
    if (W.shallow.w > 0.5) {
        float t = 1.5, previous = 0.0;
        for (int i = 0; i < steps; ++i) {
            vec3 p = vWorld + dir * t;
            if (p.y < ground_height(p.xz)) {
                vec3 hit = vWorld + dir * mix(previous, t, 0.5);
                return apply_fog(ground_radiance(hit), hit, 1.0);
            }
            previous = t;
            t *= 1.33;
        }
    }
    return sky_radiance(dir);
}

// Light the water mirrors towards `V` (rgb), and the share it mirrors of any (a).
vec4 simple_reflection(vec3 V, vec3 N) {
    vec3 dir = reflect(-V, N);
    dir.y = max(dir.y, 0.015);      // a ripple must not reflect the lake bed
    float share = F_Schlick(vec3(0.02), max(dot(N, V), 0.0)).x;
    return vec4(march_reflection(normalize(dir)) * share, share);
}

vec4 fine_reflection(vec3 V, float away) {
    if (W.drift.w > 0.5) {      // the host's own ripples
        Waves mapped = Waves(-mapped_slope(away), vec2(0.0), mat2(1.0));
        return lake_reflection(V, mapped);
    }
    float width = F.rays.z * away;
    vec2 ahead = normalize(V.xz + vec2(1e-6, 0.0));
    return lake_reflection(V, waves_at(vWorld.xz, ahead, width, width / max(V.y, 1e-3), 0));
}

void main() {
    float away = length(F.cam_pos.xyz - vWorld);
    vec3 V = (F.cam_pos.xyz - vWorld) / away;

    float depth = W.shallow.w > 0.5 ? vWorld.y - ground_height(vWorld.xz) : W.surface.y;
    if (depth <= 0.0) discard;
    // from below, shaders/underwater.frag draws the surface
    if (!gl_FrontFacing) discard;
    // rooms keep this water out, dry or with their own
    for (int i = 0; i < int(W.room_count.x); ++i)
        if (in_box(vWorld, W.room_lo[i].xyz, W.room_hi[i].xyz)) discard;
    if (SEA) {
        outColor = sea_light(depth);
        return;
    }
    // the lake has its own reflection, the floor under it must not add one
    float deepness = clamp(depth / W.surface.y, 0.0, 1.0);

    vec3 sun = F.sun_color.rgb * F.sun_dir.w * max(normalize(F.sun_dir.xyz).y, 0.0);
    float shadow = shadow_factor(vWorld, vec3(0.0, 1.0, 0.0), max(normalize(F.sun_dir.xyz).y, 0.0));
    vec3 body = mix(W.shallow.rgb, W.deep.rgb, deepness) * (sun * shadow + F.sky_color.rgb * F.sky_color.w);

    vec4 mirrored = FINE_WATER ? fine_reflection(V, away) : simple_reflection(V, ripple_normal(mapped_slope(away)));
    // the sun's path on the water goes dark inside a shadow; a painted sky has no sun
    if (!PAINTED_SKY) mirrored.rgb = mix(mirrored.rgb, min(mirrored.rgb, F.fog_color.rgb * mirrored.a), 1.0 - shadow);

    float edge = smoothstep(0.0, W.surface.z, depth);
    // shallow water lets the bed through; the reflection stays on top
    float body_alpha = edge * mix(0.45, 0.96, deepness);
    float shine = mirrored.a * edge;
    vec3 color = body * body_alpha * (1.0 - shine) + mirrored.rgb * edge;
    float alpha = 1.0 - (1.0 - body_alpha) * (1.0 - shine);

    // a broken line of foam where the water meets the ground
    float foam = (1.0 - smoothstep(0.03, 0.22, depth)) *
                 smoothstep(0.45, 0.7, texture(uRipples, vWorld.xz * 0.35 + W.motion.xy).x);
    vec3 foam_color = vec3(0.55) * (sun * shadow + F.sky_color.rgb * F.sky_color.w);
    color = mix(color, foam_color * alpha, foam);

    if (F.cam_pos.w > 1.5) { outColor = vec4(vec3(shadow), 1.0); return; }
    outColor = vec4(apply_fog(color, vWorld, alpha), alpha);
}
