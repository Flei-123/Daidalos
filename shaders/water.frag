#version 450
#extension GL_GOOGLE_include_directive : require
// Fresnel blend between the water's own colour and what it mirrors. Depth is
// read from the terrain's heightmap, so there is no depth buffer read and no
// extra pass.

layout(location = 0) in vec3 vWorld;

#include "include/frame.glsl"
#include "include/lighting.glsl"
#include "include/sky.glsl"
#include "include/water.glsl"

layout(set = 1, binding = 0) uniform sampler2D uRipples;
layout(set = 1, binding = 1) uniform sampler2D uMirror;
layout(set = 1, binding = 2) uniform sampler2D uHeight;
layout(set = 1, binding = 3) uniform sampler2D uWeights;

layout(push_constant) uniform Push {
    vec4 view;       // viewport x, y, width, height
    vec4 mirror;     // mirror texture width, height, 1 = sample it
} P;

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec4 outSurface;   // see include/surface_target.glsl

vec2 ground_uv(vec2 xz) {
    return ((xz - W.ground.xy) / W.ground.z + 0.5) / W.ground.w;
}

float ground_height(vec2 xz) {
    return textureLod(uHeight, ground_uv(xz), 0.0).r * W.heights.y + W.heights.x;
}

vec3 ripple_normal(float distance_to_eye) {
    vec2 uv = vWorld.xz * W.surface.w;
    vec2 a = texture(uRipples, uv + W.motion.xy).xy * 2.0 - 1.0;
    // motion is kept modulo one repeat, so only whole multiples of it may be used
    vec2 b = texture(uRipples, uv.yx * 0.43 - W.motion.xy + 0.37).xy * 2.0 - 1.0;
    // ripples smaller than a pixel only sparkle: calm them with distance
    float strength = W.motion.z / (1.0 + distance_to_eye * 0.012);
    vec2 slope = (a + b) * strength;
    return normalize(vec3(slope.x, 1.0, slope.y));
}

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
                return apply_fog(ground_radiance(hit), hit);
            }
            previous = t;
            t *= 1.33;
        }
    }
    return sky_radiance(dir);
}

vec3 reflection(vec3 V, vec3 N) {
    vec3 dir = reflect(-V, N);
    dir.y = max(dir.y, 0.015);      // a ripple must not reflect the lake bed
    if (P.mirror.z < 0.5) return march_reflection(normalize(dir));
    // the mirrored pass was drawn upside down within the view
    vec2 local = gl_FragCoord.xy - P.view.xy;
    vec2 pixel = vec2(local.x, P.view.w - local.y) + P.view.xy + N.xz * vec2(90.0, 60.0);
    return texture(uMirror, pixel * 0.5 / P.mirror.xy).rgb;
}

void main() {
    float away = length(F.cam_pos.xyz - vWorld);
    vec3 V = (F.cam_pos.xyz - vWorld) / away;
    vec3 N = ripple_normal(away);

    float depth = W.shallow.w > 0.5 ? W.surface.x - ground_height(vWorld.xz) : W.surface.y;
    if (depth <= 0.0) discard;
    // the lake has its own reflection, the floor under it must not add one
    outSurface = vec4(0.5, 1.0, 0.5, 1.0);
    float deepness = clamp(depth / W.surface.y, 0.0, 1.0);

    vec3 sun = F.sun_color.rgb * F.sun_dir.w * max(normalize(F.sun_dir.xyz).y, 0.0);
    float shadow = shadow_factor(vWorld, vec3(0.0, 1.0, 0.0), max(normalize(F.sun_dir.xyz).y, 0.0));
    vec3 body = mix(W.shallow.rgb, W.deep.rgb, deepness) * (sun * shadow + F.sky_color.rgb * F.sky_color.w);

    float fresnel = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 mirrored = reflection(V, N);
    // the sun's path on the water goes dark inside a shadow
    mirrored = mix(mirrored, min(mirrored, F.fog_color.rgb), 1.0 - shadow);

    float edge = smoothstep(0.0, W.surface.z, depth);
    // shallow water lets the bed through; the reflection stays on top
    float body_alpha = edge * mix(0.45, 0.96, deepness);
    float shine = fresnel * edge;
    vec3 color = body * body_alpha * (1.0 - shine) + mirrored * shine;
    float alpha = 1.0 - (1.0 - body_alpha) * (1.0 - shine);

    // a broken line of foam where the water meets the ground
    float foam = (1.0 - smoothstep(0.03, 0.22, depth)) *
                 smoothstep(0.45, 0.7, texture(uRipples, vWorld.xz * 0.35 + W.motion.xy).x);
    vec3 foam_color = vec3(0.55) * (sun * shadow + F.sky_color.rgb * F.sky_color.w);
    color = mix(color, foam_color * alpha, foam);

    if (F.cam_pos.w > 1.5) { outColor = vec4(vec3(shadow), 1.0); return; }
    // fog applies to the colour, not to its premultiplied form
    vec3 fogged = apply_fog(color / max(alpha, 1e-3), vWorld);
    outColor = vec4(fogged * alpha, alpha);
}
