// Rain on a surface: darker where it soaks in, a smooth film on top, puddles
// where it is level. Needs include/lighting.glsl first.

#include "rain_cover.glsl"

layout(constant_id = 4) const bool WET = false;     // set per pipeline, see ScenePassBits

const float FILM_ROUGHNESS = 0.22, PUDDLE_ROUGHNESS = 0.045;
const float SOAKED = 0.42;                          // share of its colour a soaked stone keeps

float cell_noise(vec2 p) { return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }

float smooth_noise(vec2 p) {
    vec2 cell = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(cell_noise(cell), cell_noise(cell + vec2(1, 0)), f.x),
               mix(cell_noise(cell + vec2(0, 1)), cell_noise(cell + vec2(1, 1)), f.x), f.y);
}

// Slope of the rings that drops draw into standing water. One drop per cell and
// second, each second somewhere else.
vec2 drop_rings(vec2 at, float seconds) {
    const float CELL = 0.17;
    vec2 cell = floor(at / CELL);
    float start = cell_noise(cell + 7.0), life = fract(seconds + start);
    float which = floor(seconds + start);
    if (cell_noise(cell + which * 0.37) > F.weather.y * 0.9) return vec2(0.0);
    vec2 middle = (cell + 0.3 + 0.4 * vec2(cell_noise(cell + which), cell_noise(cell - which))) * CELL;
    vec2 away = at - middle;
    float r = length(away), front = life * 0.06;
    float ring = sin((r - front) * 380.0) * smoothstep(0.012, 0.0, abs(r - front)) * (1.0 - life) * (1.0 - life);
    return away / max(r, 1e-3) * ring * 0.35;
}

// Where waves have hit (dai_render_wet_spots): ragged at the edge, and longer below,
// where it runs down.
float splashed(vec3 at) {
    float most = 0.0;
    float ragged = 0.65 + 0.7 * smooth_noise(vec2(at.x + at.z, at.y * 0.35) * 2.3);
    for (int i = 0; i < WET_SPOTS && F.wet_spot[i].w > 0.0; ++i) {
        vec3 away = at - F.wet_spot[i].xyz;
        away.y *= away.y < 0.0 ? 0.4 : 1.0;
        float near = 1.0 - length(away) / (F.wet_spot[i].w * ragged);
        most = max(most, F.wet_much[i / 4][i % 4] * smoothstep(0.0, 0.25, near));
    }
    return most;
}

// `ground` is the normal without its fine relief: water fills that.
void make_wet(inout Surface s, vec3 ground) {
    if (!WET || s.transparency > 0.0) return;
    float hit = smoothstep(-0.35, 0.5, ground.y);       // walls catch less, undersides nothing
    float wet = F.weather.x > 0.0 ? F.weather.x * hit * open_to_sky(s.world + ground * 0.05) : 0.0;
    wet = max(wet, splashed(s.world));
    if (wet <= 0.0) return;
    float porous = clamp((s.roughness - 0.25) / 0.45, 0.0, 1.0) * (1.0 - s.metallic);
    s.albedo *= mix(1.0, SOAKED, wet * porous);
    s.roughness = mix(s.roughness, min(s.roughness, FILM_ROUGHNESS), wet);

    float uneven = 0.65 * smooth_noise(s.world.xz * 0.45) + 0.35 * smooth_noise(s.world.xz * 1.7 + 31.0);
    float puddle = smoothstep(0.50, 0.42, uneven + 0.35 * (1.0 - wet)) * smoothstep(0.97, 0.995, ground.y) * wet;
    s.normal = normalize(mix(s.normal, ground, 0.5 * wet + 0.5 * puddle));
    s.albedo *= mix(1.0, 0.7, puddle * porous);
    s.roughness = mix(s.roughness, PUDDLE_ROUGHNESS, puddle);
    if (F.weather.y > 0.0 && puddle > 0.0) {
        vec2 rings = drop_rings(s.world.xz, F.weather.z) + drop_rings(s.world.xz + 0.13, F.weather.z * 1.13 + 0.5);
        s.normal = normalize(s.normal + vec3(rings.x, 0.0, rings.y) * puddle);
    }
}
