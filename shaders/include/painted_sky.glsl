// The sky of dai_render_painted_sky(): two gradients, one towards the brightest part
// of the horizon and one away from it, streaks of cloud that it lights from below,
// heaped clouds in front of them, and the last stars. Needs include/frame.glsl first.

#include "gradient_noise.glsl"
#include "heaped_clouds.glsl"

const float CLOUD_BASE = 0.06;      // keeps the cloud layer finite at the horizon
const float STREAKS = 3.2, FIELDS = 0.8, WARP = 0.9;       // clouds per unit of the layer
const vec3 STREAK_SHAPE = vec3(0.42, 1.5, 1.0);
const float STARS = 210.0, STAR_SIZE = 0.075;

vec3 sky_gradient(vec4 stop[SKY_STOPS], float up) {
    vec3 c = stop[0].rgb;
    for (int i = 1; i < SKY_STOPS; ++i)
        c = mix(c, stop[i].rgb, clamp((up - stop[i - 1].w) / max(stop[i].w - stop[i - 1].w, 1e-5), 0.0, 1.0));
    return c;
}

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

vec3 painted_sky(vec3 dir) {
    float ahead = dot(normalize(dir.xz + vec2(1e-6, 0.0)), F.sky_glow.xz);
    float glow = smoothstep(F.sky_glow.y, F.sky_glow.w, ahead);
    vec3 air = mix(sky_gradient(F.sky_away, dir.y), sky_gradient(F.sky_sunward, dir.y), glow);
    if (F.cloud_shape.x <= 0.0 && F.sky_stars.x <= 0.0 && F.sky_stars.w <= 0.0) return air;
    vec4 heaps = heaped_clouds(dir);
    float cover = cloud_cover(dir) * mix(0.5, 1.0, glow);
    vec3 lit = mix(F.cloud_low.rgb, F.cloud_high.rgb, clamp((dir.y - F.cloud_low.w) / (F.cloud_high.w - F.cloud_low.w), 0.0, 1.0));
    float night = clamp((dir.y - F.sky_stars.y) * F.sky_stars.z, 0.0, 1.0) * F.sky_stars.x;
    if (night > 0.0) air += stars(dir) * night * (1.0 - cover);
    return mix(air, lit, cover) * (1.0 - heaps.a) + heaps.rgb;
}
