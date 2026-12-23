#version 450
#extension GL_GOOGLE_include_directive : require
// Lays contact occlusion and floor reflections over the lit scene, in linear
// light. Each part is skipped when its setting is 0.
//
// The scene is shaded in one forward pass, so occlusion cannot be taken from
// the indirect light alone; it darkens the whole surface and is faded out where
// fog has already replaced it.

#include "include/frame.glsl"
#include "include/screen_effect.glsl"

layout(set = 1, binding = 0) uniform sampler2D uScene;
layout(set = 1, binding = 1) uniform sampler2D uDepth;
layout(set = 1, binding = 2) uniform sampler2D uOcclusion;   // half size
layout(set = 1, binding = 3) uniform sampler2D uSurface;     // normal, 1 - reflectance

layout(push_constant) uniform Push {
    vec4 view;
    vec4 settings;   // x = occlusion strength, y = reflection strength
} P;

layout(location = 0) out vec4 outColor;

const float LEVEL_FLOOR = 0.9;     // how upright a normal has to be to reflect
const float REACH = 30.0;          // metres a reflection ray travels

// The four nearest half size texels, weighted by how well their depth fits.
float occlusion_at(vec2 pixel, float here) {
    vec2 at = pixel * 0.5 - 0.5;
    ivec2 base = ivec2(floor(at));
    vec2 f = fract(at);
    ivec2 low = ivec2(P.view.xy) / 2, high = ivec2(P.view.xy + P.view.zw - 1.0) / 2;
    float sum = 0.0, weights = 0.0;
    for (int i = 0; i < 4; ++i) {
        ivec2 corner = ivec2(i & 1, i >> 1);
        ivec2 texel = clamp(base + corner, low, high);
        ivec2 full = min(texel * 2, textureSize(uDepth, 0) - 1);
        float there = length(world_at(vec2(full) + 0.5, texelFetch(uDepth, full, 0).r, P.view) - F.cam_pos.xyz);
        vec2 near = mix(1.0 - f, f, vec2(corner));
        float weight = (near.x * near.y + 0.01) * (exp(-abs(there - here) / (here * 0.02)) + 1e-4);
        sum += texelFetch(uOcclusion, texel, 0).r * weight;
        weights += weight;
    }
    return sum / weights;
}

float fog_share(float away) {
    float d = away * F.ground_color.w;
    return 1.0 - exp(-d * d);
}

// Distance the point lies behind what the camera sees there; negative = in front.
// Whatever does not rise over the reflecting floor is the floor itself, which a
// shallow ray would otherwise hit in the next pixel.
float behind_scene(vec3 point, vec4 floor_plane, out vec2 pixel, out bool on_screen) {
    vec4 clip = F.viewproj * vec4(point, 1.0);
    vec2 ndc = clip.xy / max(clip.w, 1e-6);
    on_screen = clip.w > 0.0 && all(lessThan(abs(ndc), vec2(1.0)));
    if (!on_screen) return -1.0;
    pixel = pixel_of_ndc(ndc, P.view);
    float depth = texelFetch(uDepth, ivec2(pixel), 0).r;
    if (depth >= SKY_DEPTH) return -1.0;
    vec3 seen = world_at(vec2(ivec2(pixel)) + 0.5, depth, P.view);
    float away = length(seen - F.cam_pos.xyz);
    if (dot(seen, floor_plane.xyz) - floor_plane.w < 0.004 * away) return -1.0;
    return length(point - F.cam_pos.xyz) - away;
}

// rgb = what the ray hits, a = how far to trust it.
vec4 reflected(vec3 at, vec3 N, vec3 dir, float noise) {
    vec4 floor_plane = vec4(N, dot(N, at));
    const int STEPS = 28;
    const float growth = 1.18;
    float step_size = REACH * (growth - 1.0) / (pow(growth, float(STEPS)) - 1.0);
    float previous = 0.0, t = step_size * (0.3 + 0.7 * noise);
    vec2 pixel;
    bool on_screen;
    for (int i = 0; i < STEPS; ++i) {
        float behind = behind_scene(at + dir * t, floor_plane, pixel, on_screen);
        if (!on_screen) return vec4(0.0);
        // deeper than one step means the ray passed behind something thin
        if (behind > 0.0 && behind < step_size + 0.25) {
            float low = previous, high = t;
            for (int k = 0; k < 6; ++k) {
                float middle = (low + high) * 0.5;
                if (behind_scene(at + dir * middle, floor_plane, pixel, on_screen) > 0.0) high = middle; else low = middle;
            }
            float miss = behind_scene(at + dir * high, floor_plane, pixel, on_screen);
            if (!on_screen) return vec4(0.0);
            // At a silhouette the search ends where the depth jumps: the ray
            // passed behind that object and did not touch it.
            float tolerance = 0.03 + 0.01 * length(at + dir * high - F.cam_pos.xyz);
            float touched = 1.0 - smoothstep(tolerance, 3.0 * tolerance, miss);
            if (touched > 0.0) {
                vec2 border = 1.0 - abs(ndc_of_pixel(pixel, P.view));
                float edge = smoothstep(0.0, 0.12, min(border.x, border.y));
                float trust = touched * edge * smoothstep(REACH, REACH * 0.6, high);
                return vec4(texelFetch(uScene, ivec2(pixel), 0).rgb, trust);
            }
        }
        previous = t;
        t += step_size;
        step_size *= growth;
    }
    return vec4(0.0);
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    vec3 color = texelFetch(uScene, pixel, 0).rgb;
    float depth = texelFetch(uDepth, pixel, 0).r;
    if (depth >= SKY_DEPTH) { outColor = vec4(color, 1.0); return; }
    vec3 at = world_at(gl_FragCoord.xy, depth, P.view);
    float away = length(at - F.cam_pos.xyz);
    float clear_air = 1.0 - fog_share(away);

    if (P.settings.x > 0.0) {
        float open = pow(occlusion_at(gl_FragCoord.xy, away), P.settings.x);
        color *= mix(1.0, open, clear_air);
    }
    if (P.settings.y > 0.0) {
        vec4 surface = texelFetch(uSurface, pixel, 0);
        float reflectance = (1.0 - surface.a) * P.settings.y * clear_air;
        vec3 N = normalize(surface.xyz * 2.0 - 1.0);
        if (reflectance > 0.004 && N.y > LEVEL_FLOOR) {
            vec3 dir = reflect(-view_direction(gl_FragCoord.xy, P.view), N);
            vec4 hit = reflected(at, N, dir, interleaved_noise(gl_FragCoord.xy));
            color = mix(color, hit.rgb, clamp(reflectance, 0.0, 1.0) * hit.a);
        }
    }
    outColor = vec4(color, 1.0);
}
