// Surfaces drawn in a share of the samples only.
#include "noise.glsl"

float fade_pattern(vec2 pixel, float picture) {
    return interleaved_noise(pixel + NOISE_PER_PICTURE * picture);
}

// One level of detail gives way to another: each has its share of the pattern
// (PatternShare in src/rhi_vulkan_lod.hpp), so nothing is missing or drawn twice.
// The bounds are in the upper half of the instance flags, in 255ths.
bool in_pattern_share(uint flags, float at) {
    if ((flags >> 16) == 0u) return true;
    float from = float((flags >> 16) & 255u) / 255.0, to = float(flags >> 24) / 255.0;
    return at >= from && (at < to || to == 1.0);
}

// The samples of a pixel lie evenly in the pattern: averaged they come within a
// quarter of the share in one picture, without the grain of whole pixels.
const float SAMPLE_AT[4] = float[](0.0, 0.5, 0.25, 0.75);

int samples_in_share(uint flags, float pattern) {
    int mask = 0;
    for (int i = 0; i < 4; ++i)
        if (in_pattern_share(flags, fract(pattern + SAMPLE_AT[i]))) mask |= 1 << i;
    return mask;
}

int samples_covered(float share, float pattern) {
    int mask = 0;
    for (int i = 0; i < 4; ++i)
        if (fract(pattern + SAMPLE_AT[i]) < share) mask |= 1 << i;
    return mask;
}

// Leaves too small for a pixel face all ways. Each picture shows a few of them, their
// average is lit like all: one mean normal would be too dark or too bright.
vec3 stray_normal(vec3 n, vec3 to_eye, float by, vec2 pixel, float picture) {
    uvec3 h = uvec3(uvec2(pixel), uint(picture)) * uvec3(1597334673u, 3812015801u, 2798796415u);
    uint k = (h.x ^ h.y ^ h.z) * 1597334673u;
    float z = float(k & 0xFFFFu) / 32767.5 - 1.0, turn = float(k >> 16) * 9.58738e-5;
    vec3 way = vec3(sqrt(max(1.0 - z * z, 0.0)) * vec2(cos(turn), sin(turn)), z);
    n = normalize(n + by * way * 0.999);
    return dot(n, to_eye) < 0.0 ? reflect(n, to_eye) : n;       // a back is not seen
}
