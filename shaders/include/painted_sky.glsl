// The sky of dai_render_painted_sky(): two gradients, one towards the brightest part
// of the horizon and one away from it, streaks of cloud that it lights from below,
// heaped clouds in front of them, and the last stars. Needs include/frame.glsl first.

#include "gradient_noise.glsl"
#include "heaped_clouds.glsl"
#include "sky_gradient.glsl"
#include "lightning.glsl"

const float CLOUD_BASE = 0.06;      // keeps the cloud layer finite at the horizon
const float STREAKS = 3.2, FIELDS = 0.8, WARP = 0.9;       // clouds per unit of the layer
const vec3 STREAK_SHAPE = vec3(0.42, 1.5, 1.0);
const float STARS = 210.0, STAR_SIZE = 0.075;

// How much of the sky behind them the clouds cover.
float cloud_cover(vec3 dir) {
    float height = max(dir.y, 0.0) + CLOUD_BASE;
    vec2 layer = vec2(dir.x, -dir.z) / height + F.cloud_shape.yz;
    // towards the horizon a pixel holds more of the layer than its finest streaks
    float pixel = F.rays.z * STREAKS / (height * height);
    float octaves = clamp(-log2(max(pixel, 1e-6)), 0.0, 9.0);
    vec3 at = vec3(layer, F.cloud_shape.w);
    float warp = layered_noise(at * WARP, 4.0, 0.5);
    vec3 bent = at + vec3(1.4, 0.5, 0.0) * warp;
    float streaks = smoothstep(0.41, 0.66, layered_noise(bent * STREAK_SHAPE * STREAKS, octaves, 0.62));
    float fields = smoothstep(0.33, 0.54, layered_noise(at * FIELDS + 31.0, 3.0, 0.5));
    return streaks * fields * F.cloud_shape.x;
}

float stars(vec3 dir) {
    vec3 at = dir * STARS;
    ivec3 cell = ivec3(floor(at));
    float light = 0.0;
    for (int i = 0; i < 27; ++i) {
        ivec3 near = cell + ivec3(i % 3, (i / 3) % 3, i / 9) - 1;
        vec3 random = random_in_cell(near);
        float away = length(at - vec3(near) - random);
        light += smoothstep(STAR_SIZE, 0.0, away) * pow(random_in_cell(near + 977).x, 14.0);
    }
    return light;
}

// Without the shapes of clouds and stars, for what blurs them anyway.
vec3 blurred_painted_sky(vec3 dir) {
    float cover = max(F.cloud_shape.x * 0.4, F.sky_stars.w * 0.85) * smoothstep(0.0, 0.25, dir.y);
    return mix(clear_sky(dir), mix(F.cloud_low.rgb, F.cloud_high.rgb, 0.4), cover) + cloud_flash(dir, 0.6);
}

vec3 painted_sky(vec3 dir) {
    float glow = sky_glow(dir);
    vec3 air = clear_sky(dir);
    if (F.cloud_shape.x <= 0.0 && F.sky_stars.x <= 0.0 && F.sky_stars.w <= 0.0) return air + cloud_flash(dir, 0.0);
    vec4 heaps = heaped_clouds(dir);
    float cover = cloud_cover(dir) * mix(0.5, 1.0, glow);
    vec3 lit = mix(F.cloud_low.rgb, F.cloud_high.rgb, clamp((dir.y - F.cloud_low.w) / (F.cloud_high.w - F.cloud_low.w), 0.0, 1.0));
    float night = clamp((dir.y - F.sky_stars.y) * F.sky_stars.z, 0.0, 1.0) * F.sky_stars.x;
    if (night > 0.0) air += stars(dir) * night * (1.0 - cover);
    // heaps are brighter where they are thinner: their own light says where
    float thick = max(cover * 0.6, heaps.a * clamp(dot(heaps.rgb, vec3(1.0)) / (dot(F.cloud_high.rgb, vec3(1.0)) + 1e-5), 0.15, 1.0));
    return mix(air, lit, cover) * (1.0 - heaps.a) + heaps.rgb + cloud_flash(dir, thick);
}
