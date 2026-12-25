// Broken limestone with snow on its ledges (include/dai_alpine.h), computed in world
// space. Every part of the relief also gives its climb, so the normal is exact where
// differences between pixels would shimmer. Needs frame.glsl and terrain.glsl first.

#include "gradient_noise.glsl"

const vec3 WALLS = vec3(0.026, 0.044, 0.026), BLOCKS = vec3(0.095, 0.150, 0.095);     // per metre: wider than high
const float WALL_RELIEF = 30.0, BLOCK_RELIEF = 9.0, WEATHER_RELIEF = 9.0;              // metres
const float WEATHER = 0.045;        // per metre
const float BEND = 24.0;            // metres by which weathering bends the straight breaks

struct AlpineGround {
    vec3 albedo;
    vec3 normal;
};

// Octaves of a noise that a pixel of `width` metres can show.
float octaves_shown(float per_metre, float width) { return clamp(-log2(2.0 * width * per_metre), 0.0, 10.0); }

// Broken stone, about -0.3..0.3: every cell is a plane with its own tilt. xyz = climb.
vec4 facets(vec3 p) {
    ivec3 cell = ivec3(floor(p));
    vec3 nearest = vec3(0.0), tilt = vec3(0.0);
    float least = 1e9;
    for (int i = 0; i < 27; ++i) {
        ivec3 at = cell + ivec3(i % 3, (i / 3) % 3, i / 9) - 1;
        vec3 middle = vec3(at) + random_in_cell(at), away = p - middle;
        float d = dot(away, away);
        if (d >= least) continue;
        least = d;
        nearest = away;
        tilt = random_in_cell(at + 7919) - 0.5;
    }
    return vec4(tilt, dot(nearest, tilt));
}

// `weather` bends the lookup by the same way along all axes, which the climb has to follow.
vec4 bent_facets(vec3 world, vec3 per_metre, vec4 weather, float width) {
    float shown = 1.0 - smoothstep(0.3, 1.0, width * per_metre.x);
    if (shown <= 0.0) return vec4(0.0);
    vec4 f = facets((world + BEND * weather.w) * per_metre);
    vec3 climb = f.xyz * per_metre;
    return vec4(climb + BEND * dot(climb, vec3(1.0)) * weather.xyz, f.w) * shown;
}

vec3 leaned(vec3 N, vec3 climb) { return normalize(N - (climb - N * dot(climb, N))); }

AlpineGround alpine_ground(vec3 world, vec3 N, float width) {
    vec4 weather = layered_climb(world * WEATHER, octaves_shown(WEATHER, width), 0.66) * vec4(vec3(WEATHER), 1.0);
    vec4 walls = bent_facets(world, WALLS, weather, width), blocks = bent_facets(world, BLOCKS, weather, width);
    vec3 climb = T.rock_light.w * (walls.xyz * WALL_RELIEF + blocks.xyz * BLOCK_RELIEF + weather.xyz * WEATHER_RELIEF);
    vec3 broken = leaned(N, climb);

    float streaks = layered_noise(world * vec3(0.11, 0.018, 0.11), octaves_shown(0.11, width), 0.6);
    float tone = weather.w * 0.65 + streaks * 0.35 + (walls.w + blocks.w) * 0.22;
    vec3 rock = mix(T.rock_dark.rgb, T.rock_light.rgb, clamp((tone - 0.38) / 0.24, 0.0, 1.0));

    float patches = layered_noise(world * 0.03 + 91.0, octaves_shown(0.03, width), 0.68);
    float ledge = (patches * 0.75 + broken.y - T.rock_dark.w) / 0.13;
    float high = (patches * 500.0 + world.y - T.snow_line.x) / (T.snow_line.y - T.snow_line.x);
    float snow = clamp(ledge, 0.0, 1.0) * mix(T.snow.w, 1.0, clamp(high, 0.0, 1.0));
    return AlpineGround(mix(rock, T.snow.rgb, snow), normalize(mix(broken, leaned(N, climb * 0.25), snow)));
}
