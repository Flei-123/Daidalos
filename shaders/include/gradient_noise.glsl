#ifndef GRADIENT_NOISE_GLSL
#define GRADIENT_NOISE_GLSL
// Noise without a repeat, for things the size of a landscape: any tile would show
// from a mountain. Whole numbers are scrambled instead of sin() of floats, so every
// graphics card gets the same picture.

// M. Jarzynski and M. Olano, "Hash Functions for GPU Rendering" (pcg3d)
uvec3 scrambled(uvec3 v) {
    v = v * 1664525u + 1013904223u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    v ^= v >> 16u;
    v.x += v.y * v.z; v.y += v.z * v.x; v.z += v.x * v.y;
    return v;
}

vec3 random_in_cell(ivec3 cell) { return vec3(scrambled(uvec3(cell)) >> 8u) / 16777215.0; }

const float NOISE_GAIN = 1.4;       // brings the values to about -1..1

// xyz = how it climbs, w = the value (I. Quilez, "Gradient Noise Derivatives").
vec4 gradient_noise(vec3 p) {
    ivec3 cell = ivec3(floor(p));
    vec3 f = fract(p);
    vec3 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0), du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
    vec3 lean[8];
    float v[8];
    for (int i = 0; i < 8; ++i) {
        ivec3 corner = ivec3(i & 1, (i >> 1) & 1, i >> 2);
        lean[i] = random_in_cell(cell + corner) * 2.0 - 1.0;
        v[i] = dot(lean[i], f - vec3(corner));
    }
    vec3 share[8];
    float value = 0.0;
    vec3 climb = vec3(0.0);
    for (int i = 0; i < 8; ++i) {
        vec3 side = vec3(i & 1, (i >> 1) & 1, i >> 2);
        vec3 w = mix(1.0 - u, u, side), dw = mix(-du, du, side);
        value += w.x * w.y * w.z * v[i];
        climb += w.x * w.y * w.z * lean[i] + v[i] * vec3(dw.x * w.y * w.z, w.x * dw.y * w.z, w.x * w.y * dw.z);
    }
    return vec4(climb, value) * NOISE_GAIN;
}

// Octaves, each half the size and `keep` as strong. `octaves` need not be whole: the
// last one fades in, so detail grows without a step as things come nearer.
// xyz = how it climbs, w = 0..1, 0.5 on average.
vec4 layered_climb(vec3 p, float octaves, float keep) {
    vec4 sum = vec4(0.0);
    float strength = 1.0, all = 0.0, size = 1.0;
    for (; octaves > 0.0; octaves -= 1.0) {
        float share = strength * min(octaves, 1.0);
        sum += gradient_noise(p) * vec4(vec3(size), 1.0) * share;
        all += share;
        strength *= keep;
        size *= 2.0;
        p = p * 2.0 + 17.0;     // away from the origin, where all octaves are 0 together
    }
    return vec4(0.0, 0.0, 0.0, 0.5) + 0.5 * sum / max(all, 1e-6);
}

float layered_noise(vec3 p, float octaves, float keep) { return layered_climb(p, octaves, keep).w; }
#endif
