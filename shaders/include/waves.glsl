// The small waves of a lake as slopes, endless and without a repeat. Waves finer
// than a pixel cannot be drawn, but they are what pulls a reflection into streaks:
// they come back as `spread`. Needs include/frame.glsl and include/water.glsl first.

#include "gradient_noise.glsl"

struct Waves {
    vec2 slope;         // of the surface along x and z
    vec2 spread;        // how far slopes scatter within the pixel, along and across the waves' way
    mat2 way;           // across and along the waves' way -> x and z
};

const int WAVE_OCTAVES = 9;
const float LONGEST = 1.6;          // of the repeat a host gives for its ripples
const float OCTAVE_SLOPE = 0.04;    // of each octave at full strength
const float CROSSING = 0.16;        // radians between the ways of one octave and the next
const float CHANGE = 0.55;          // how fast a wave of one metre becomes another one, per second
const float PATCHES = 0.021;        // gusts per metre
const float CALM = 0.35;            // what is left of the waves between two gusts

// Gusts roughen a lake in patches; between them it is a mirror.
float gust(vec2 at) {
    if (W.waves.w <= 0.0) return 1.0;
    float wind = smoothstep(0.42, 0.62, layered_noise(vec3(at.x * 0.4, at.y, W.drift.z * 0.05) * PATCHES, 3.0, 0.5));
    return mix(1.0, mix(CALM, 1.7, wind), W.waves.w);
}

// `width` and `length_seen` are what the pixel covers of the water across and along `ahead`,
// `first` the longest octave wanted.
Waves waves_at(vec2 xz, vec2 ahead, float width, float length_seen, int first) {
    Waves w = Waves(vec2(0.0), vec2(0.0), mat2(vec2(-W.waves.y, W.waves.x), W.waves.xy));
    vec2 at = transpose(w.way) * (xz - W.drift.xy);
    float strength = W.motion.z * OCTAVE_SLOPE * gust(at), per_metre = W.surface.w / LONGEST * exp2(float(first));
    for (int i = first; i < WAVE_OCTAVES; ++i) {
        float turn = CROSSING * (float(i & 1) * 2.0 - 1.0);
        mat2 crossed = mat2(cos(turn), sin(turn), -sin(turn), cos(turn));
        vec2 travel = w.way * crossed[1];
        float seen = length(vec2(dot(travel, vec2(-ahead.y, ahead.x)) * width, dot(travel, ahead) * length_seen));
        float drawn = 1.0 - smoothstep(0.25, 0.9, seen * per_metre);
        if (drawn > 0.0) {
            vec2 p = (transpose(crossed) * at) * per_metre * vec2(W.waves.z, 1.0);
            vec3 climb = gradient_noise(vec3(p, W.drift.z * CHANGE * sqrt(per_metre)) + float(i) * 37.0).xyz;
            w.slope += w.way * (crossed * (climb.xy * vec2(W.waves.z, 1.0))) * (strength * drawn);
        }
        w.spread += (1.0 - drawn * drawn) * strength * strength * vec2(W.waves.z * W.waves.z, 1.0);
        per_metre *= 2.0;
    }
    w.spread = sqrt(w.spread);
    return w;
}
