// What a lake shows of the mirrored pass (src/rhi_vulkan_reflection.cpp): the scene
// seen from under the surface, so land, trees, sky, glass and everything that glows
// are in it. Needs include/lighting.glsl, air_light.glsl and waves.glsl first.

layout(set = 1, binding = 1) uniform sampler2D uMirror;
layout(set = 1, binding = 5) uniform sampler2D uMirrorDepth;

// waves that move the surface break the picture up themselves
const int MIRROR_TAPS = SEA ? 3 : 6, MIRROR_LAMP_STEPS = SEA ? 2 : LAMP_STEPS;
const float NOTHING_THERE = 20000.0;    // metres to the sky

vec4 mirror_row(int k) { return vec4(W.mirror[0][k], W.mirror[1][k], W.mirror[2][k], W.mirror[3][k]); }

vec2 mirror_place(vec3 at) {
    vec4 seen = W.mirror * vec4(at, 1.0);
    return seen.xy / max(seen.w, 1e-4) * 0.5 + 0.5;
}

// How far from the water at `at` that lies which the mirror shows at `uv`. Solved
// along the view ray: the mirror's depth is squeezed by its clip plane, and the
// inverse of such a matrix is too coarse for a mountain.
float mirrored_distance(vec3 at, vec3 towards, vec2 uv) {
    vec2 at_texel = (W.pane.xy + clamp(uv, 0.0, 0.9999) * W.pane.zw) * vec2(textureSize(uMirrorDepth, 0));
    float depth = texelFetch(uMirrorDepth, ivec2(at_texel), 0).r;      // between two depths there is nothing
    if (no_surface(depth)) return NOTHING_THERE;
    vec3 eye = vec3(F.cam_pos.x, 2.0 * W.surface.x - F.cam_pos.y, F.cam_pos.z);
    vec3 ray = normalize(towards - eye);
    vec4 row = mirror_row(2) - depth * mirror_row(3);
    float metres = -dot(row, vec4(eye, 1.0)) / dot(row.xyz, ray);
    return max(metres - length(at - eye), 0.5);
}

vec3 mirrored_light(vec3 at, vec3 dir, float metres) {
    vec3 there = at + dir * metres;
    vec2 uv = mirror_place(there);
    // once more with the distance of what was found: near things move less than far ones
    there = at + dir * mirrored_distance(at, there, uv);
    uv = mirror_place(there);
    vec2 beyond = max(abs(uv - 0.5) - 0.48, 0.0) / 0.02;
    float outside = clamp(max(beyond.x, beyond.y), 0.0, 1.0);
    vec3 seen = textureLod(uMirror, W.pane.xy + clamp(uv, 0.0, 1.0) * W.pane.zw, 0.0).rgb;
    if (outside <= 0.0) return seen;
    // every tap of a sea may end here, and clouds are followed step by step
    return mix(seen, SEA ? blurred_sky(dir) : sky_radiance(dir), outside);
}

vec2 normal_random(vec2 u) {
    return sqrt(-2.0 * log(max(1.0 - u.x, 1e-6))) * vec2(cos(6.2831853 * u.y), sin(6.2831853 * u.y));
}

// Light the lake throws towards `V` (rgb), and the share it throws of any (a). Every
// tap is one little facet of the waves that the pixel cannot show.
vec4 lake_reflection(vec3 V, Waves waves) {
    vec2 noise = vec2(interleaved_noise(gl_FragCoord.xy + NOISE_PER_PICTURE * F.quality.w),
                      interleaved_noise(gl_FragCoord.yx + 47.0 + NOISE_PER_PICTURE * F.quality.w));
    float metres = mirrored_distance(vWorld, vWorld, mirror_place(vWorld));
    vec4 sum = vec4(0.0);
    float all = 1e-5;
    int taps = samples_here(MIRROR_TAPS, 2);
    for (int i = 0; i < taps; ++i) {
        vec2 u = vec2((float(i) + noise.x) / float(taps), fract(noise.y + float(i) * 0.61803399));
        vec2 slope = waves.slope + waves.way * (normal_random(u) * waves.spread);
        vec3 facet = normalize(vec3(-slope.x, 1.0, -slope.y));
        float shows = dot(facet, V) / facet.y;      // facets that look away are hidden by others
        if (shows <= 0.0) continue;
        vec3 dir = reflect(-V, facet);
        dir.y = max(abs(dir.y), 1e-3);              // light that hits the next wave goes on from there
        float share = F_Schlick(vec3(0.02), dot(facet, V)).x;
        sum += vec4(mirrored_light(vWorld, normalize(dir), metres), 1.0) * (share * shows);
        all += shows;
    }
    sum /= all;
    vec3 level = vec3(-V.x, V.y, -V.z);
    sum.rgb += lamps_in_air(vWorld, level, metres, noise.x, MIRROR_LAMP_STEPS) * sum.a;
    return sum;
}
