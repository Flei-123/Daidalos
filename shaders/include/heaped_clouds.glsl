// Fair weather clouds: heaps over a flat base. A ray is followed through their layer
// until it meets one, and what it meets is lit like any body. Needs
// include/frame.glsl and include/gradient_noise.glsl first, in a fragment shader.

#include "noise.glsl"

const float HEAPS = 0.8;            // per unit, 1 = height of their base
const float HEAP_HEIGHT = 0.5, HEAP_CLOSING = 0.24;        // the layer they fill, and how they narrow in it
const int HEAP_STEPS = 10, HEAP_HALVINGS = 4;
const float HEAP_KEEP = 0.5;        // strength of each octave next to the one before
const float HEAP_EDGE = 0.03;       // of the noise, over which an edge thins out
const float HEAP_THIN = 0.07;       // the sun shines through what is not denser
const float HEAP_DETAIL = 0.09;      // most that the octaves after the second add
const float SUN_STEP = 0.22;        // towards the sun, to see what lies in its way
const float HEAPS_BEGIN = 0.03, HEAPS_FULL = 0.12;         // sines: lower ones are lost in the haze

// xyz = how the density climbs, w = density, above 0 inside. `up` = height in the layer, 0..1.
vec4 heap_density(vec3 at, float up, float octaves) {
    vec4 n = layered_climb(at * HEAPS, octaves, HEAP_KEEP);
    n.w -= mix(0.66, 0.42, F.sky_stars.w) + HEAP_CLOSING * up * sqrt(max(up, 0.0));
    n.z -= 1.5 * HEAP_CLOSING * sqrt(max(up, 0.0)) / (HEAP_HEIGHT * HEAPS);
    return n;
}

// rgb = their light times what they cover, a = what they cover.
vec4 heaped_clouds(vec3 dir) {
    float seen = smoothstep(HEAPS_BEGIN, HEAPS_FULL, dir.y);
    if (F.sky_stars.w <= 0.0 || seen <= 0.0) return vec4(0.0);
    vec3 way = vec3(dir.x, -dir.z, dir.y) / dir.y;      // per unit of height; the layer's y runs along -z
    vec3 moved = vec3(F.cloud_shape.yz, F.cloud_shape.w);
    float octaves = clamp(-log2(max(F.rays.z * HEAPS / (dir.y * dir.y), 1e-6)), 0.0, 6.0);
    // finer than two steps would show the steps
    float stride = HEAP_HEIGHT * HEAPS / (dir.y * float(HEAP_STEPS - 1));
    float followed = clamp(2.0 - log2(stride * 2.0), 2.0, octaves);

    const float STRIDE = 1.0 / float(HEAP_STEPS - 1);
    // every pixel starts elsewhere, or thin wisps would show the steps as stripes
    float begin = interleaved_noise(gl_FragCoord.xy + NOISE_PER_PICTURE * F.quality.w);
    float densest = -1.0, met = -1.0;
    for (int i = 0; i < HEAP_STEPS; ++i) {
        float up = (float(i) + begin) * STRIDE;
        vec3 at = way * (1.0 + HEAP_HEIGHT * up) + moved;
        float here = heap_density(at, up, 2.0).w;
        if (here > -HEAP_DETAIL) here = heap_density(at, up, followed).w;
        densest = max(densest, here);
        if (here > 0.0 && met < 0.0) met = up;
        if (here > HEAP_THIN) break;
    }
    float cover = smoothstep(-HEAP_EDGE, HEAP_EDGE, densest) * seen;
    if (cover <= 0.0) return vec4(0.0);

    float up = max(met, 0.0), outside = max(up - STRIDE, 0.0);
    for (int i = 0; i < HEAP_HALVINGS && met > 0.0; ++i) {
        float middle = 0.5 * (outside + up);
        bool in_it = heap_density(way * (1.0 + HEAP_HEIGHT * middle) + moved, middle, followed).w > 0.0;
        if (in_it) up = middle; else outside = middle;
    }
    vec3 at = way * (1.0 + HEAP_HEIGHT * up) + moved;
    vec3 sun = normalize(F.sun_dir.xyz * vec3(1.0, 1.0, -1.0)).xzy;
    float facing = dot(normalize(-heap_density(at, up, octaves).xyz + vec3(0.0, 0.0, 1e-5)), sun);
    float in_the_way = heap_density(at + sun * SUN_STEP, up + sun.z * SUN_STEP / HEAP_HEIGHT, 3.0).w;
    float thin = 1.0 - smoothstep(0.0, HEAP_THIN, densest);
    float lit = 0.12 + 0.45 * facing + 0.55 * up - 2.5 * max(in_the_way, 0.0) + 0.35 * thin;
    return vec4(mix(F.cloud_low.rgb, F.cloud_high.rgb, clamp(lit, 0.0, 1.0)) * cover, cover);
}
