#ifndef FOG_GLSL
#define FOG_GLSL
// The air: a haze that thickens with distance, and a layer on the ground that
// thins out upwards. With AIR (include/dai_air.h) also a haze that is thinner over
// high ground and takes the colour of the horizon it lies in front of, and a ground
// layer that lies in banks. Needs include/frame.glsl first.

#include "gradient_noise.glsl"
#include "noise.glsl"
#include "sky_gradient.glsl"

layout(constant_id = 12) const bool AIR = false;    // set per pipeline, see ScenePassBits

const int BANK_STEPS = 5;
const float BANK_FLATNESS = 2.6;        // how much wider than high a bank is

float ground_fog_level() { return AIR ? F.mist.x : 0.0; }

// Optical depth over `metres` from `from` along `dir` of air whose density is 1 at
// height 0 and falls to a third in 1 / per_metre.
float layer_depth(float height, float climb_per_metre, float metres, float per_metre) {
    // below the ground it gets no thicker, or a camera in a valley sees nothing
    float start = max(height, 0.0) * per_metre;
    float climb = clamp(climb_per_metre * metres * per_metre, -start, 60.0);
    float mean = abs(climb) > 1e-3 ? (1.0 - exp(-climb)) / climb : 1.0;
    return exp(-start) * mean * metres;
}

// Around 1: how thick the ground layer is here compared with everywhere.
float mist_bank(vec3 at) {
    vec3 p = (at + vec3(F.mist_drift.x, 0.0, F.mist_drift.y)) * F.mist.z * vec3(1.0, BANK_FLATNESS, 1.0);
    p.y += F.mist_drift.z;
    float thick = smoothstep(0.36, 0.70, layered_noise(p, 3.0, 0.58));
    return mix(1.0, thick * 2.0, F.mist.y);
}

// The banks a ray meets, weighted by how much of the layer lies there.
float mist_banks(vec3 from, vec3 dir, float metres) {
    float top = 4.0 / F.ground_fog.y;
    float reach = dir.y > 1e-4 ? min(metres, max(top - (from.y - F.mist.x), 0.0) / dir.y) : metres;
    // the same noise as everything averaged over pictures: steps turn into grain, grain into nothing
    float shift = interleaved_noise(NOISE_PLACE + NOISE_PER_PICTURE * F.quality.w);
    int steps = samples_here(BANK_STEPS, 2);
    float sum = 0.0, all = 1e-6;
    for (int i = 0; i < steps; ++i) {
        vec3 at = from + dir * (reach * (float(i) + shift) / float(steps));
        float here = exp(-max(at.y - F.mist.x, 0.0) * F.ground_fog.y);
        sum += here * mist_bank(at);
        all += here;
    }
    return sum / all;
}

float ground_fog_depth(vec3 from, vec3 dir, float metres) {
    if (F.ground_fog.x <= 0.0) return 0.0;
    float depth = F.ground_fog.x * layer_depth(from.y - ground_fog_level(), dir.y, metres, F.ground_fog.y);
    if (AIR && F.mist.y > 0.0 && depth > 1e-3) depth *= mist_banks(from, dir, metres);
    return depth;
}

// Droplets of the ground layer at one place, per metre.
float ground_fog_at(vec3 at) {
    float density = F.ground_fog.x * exp(-max(at.y - ground_fog_level(), 0.0) * F.ground_fog.y);
    return AIR && F.mist.y > 0.0 ? density * mist_bank(at) : density;
}

// Where the way of the light to the camera ends. A mirrored view is taken from under
// the water, and the air between water and camera is the water's own business.
vec3 view_begins(vec3 seen) {
    float below = F.cam_right.w - F.cam_pos.y;
    return below <= 0.0 ? F.cam_pos.xyz : mix(F.cam_pos.xyz, seen, clamp(below / max(seen.y - F.cam_pos.y, 1e-4), 0.0, 1.0));
}

// Haze without a colour of its own (marked by a cosine no direction has) is the sky
// behind it: with any other, mountains far away stand before the sky like cardboard.
vec3 haze_color(vec3 dir) {
    if (F.haze_from.w > 1.0) return clear_sky(dir);
    float ahead = dot(dir, F.haze_from.xyz);
    return mix(F.haze.rgb, F.haze_sunward.rgb, clamp((ahead - F.haze_from.w) / (0.995 - F.haze_from.w), 0.0, 1.0));
}

// What `metres` of air leave of the light from behind them, and what they add.
struct Air { float clear; vec3 glow; };

Air air_between(vec3 from, vec3 dir, float metres) {
    float even = metres * F.ground_color.w;
    float mist = even * even + ground_fog_depth(from, dir, metres);
    if (!AIR) return Air(exp(-mist), F.fog_color.rgb * (1.0 - exp(-mist)));
    float haze = F.haze.w * layer_depth(from.y, dir.y, metres, F.haze_sunward.w);
    vec3 color = haze > 0.0 ? haze_color(dir) : vec3(0.0);
    float all = mist + haze, clear = exp(-all);
    // both lie along the whole way, so each gives its share of the light
    return Air(clear, (F.fog_color.rgb * mist + color * haze) * ((1.0 - clear) / max(all, 1e-6)));
}

float clear_air(vec3 from, vec3 dir, float metres) { return air_between(from, dir, metres).clear; }
#endif
