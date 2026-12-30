// What is seen through glass. Thin, smooth panes only let light through, which blending
// does; glass that is thick, rough, cracked or wet bends it and reads a copy of the scene
// (src/rhi_vulkan_glass.cpp). Needs lighting.glsl and material.glsl first.

layout(constant_id = 22) const bool BENDS = false;      // set per pipeline, see ScenePassBits

layout(set = 3, binding = 0) uniform sampler2D uBehind;         // linear light, each level half as large
layout(set = 3, binding = 1) uniform sampler2D uBehindDepth;    // without any glass

const float TINT_DEPTH = 0.01;          // metres after which white light has the colour of the glass
const float FLATTEST = 0.25;            // cosine: at the very rim a path through the glass has no end
const float EDGE = 0.06;                // of the picture, where bending dies away: there is nothing beyond
const float FARTHEST_BLUR = 4.0;        // metres behind the glass
const float CLEAR_ROUGHNESS = 0.1;       // mirrors src/rhi_vulkan_glass.hpp: up to there the levels are not filled
const float LAST_LEVEL = 5.0;          // LEVELS - 1 there; textureQueryLevels() is 1 on lavapipe
const float GOES_IN_FRONT = 2e-4;       // share of the distance (reversed depth is near / distance)

vec2 on_screen(vec3 world) {
    vec4 clip = F.viewproj * vec4(world, 1.0);
    return clip.xy / clip.w;
}

vec3 world_at(vec2 screen, float depth) {
    vec4 world = F.invviewproj * vec4(screen, depth, 1.0);
    return world.xyz / world.w;
}

// The way of the light through the glass, from where it is seen to where it came in.
vec3 way_through(vec3 normal, vec3 to_eye, float thickness, float index) {
    vec3 into = refract(-to_eye, normal, 1.0 / index);
    return into * (thickness / max(-dot(into, normal), FLATTEST));
}

vec3 left_by_tint(vec3 tint, float metres) { return pow(clamp(tint, vec3(1e-3), vec3(1.0)), vec3(metres / TINT_DEPTH)); }

// One level, read as a cubic B-spline by four samples: a small level alone shows its
// large pixels, and scattered samples show as grain wherever no pictures are averaged.
vec3 behind_smooth(vec2 uv, float level) {
    vec2 size = vec2(max(textureSize(uBehind, 0) >> int(level), ivec2(1)));
    vec2 at = uv * size - 0.5, t = fract(at), t2 = t * t, t3 = t2 * t;
    vec2 w0 = (1.0 - 3.0 * t + 3.0 * t2 - t3) / 6.0, w1 = (4.0 - 6.0 * t2 + 3.0 * t3) / 6.0, w3 = t3 / 6.0;
    vec2 low = w0 + w1, high = 1.0 - low;
    vec2 a = (floor(at) - 0.5 + w1 / low) / size, b = (floor(at) + 1.5 + w3 / high) / size;
    return low.y * (low.x * textureLod(uBehind, a, level).rgb + high.x * textureLod(uBehind, vec2(b.x, a.y), level).rgb) +
           high.y * (low.x * textureLod(uBehind, vec2(a.x, b.y), level).rgb + high.x * textureLod(uBehind, b, level).rgb);
}

vec3 behind_blurred(vec2 uv, float pixels) {
    float level = min(log2(max(pixels, 1.0)), LAST_LEVEL), below = floor(level);
    if (level <= 0.0) return textureLod(uBehind, uv, 0.0).rgb;
    vec3 fine = below > 0.0 ? behind_smooth(uv, below) : textureLod(uBehind, uv, 0.0).rgb;
    return mix(fine, behind_smooth(uv, min(below + 1.0, LAST_LEVEL)), level - below);
}

// Pixels over which rough glass spreads what lies there.
float blur_behind(vec3 world, vec2 screen, float depth, float roughness) {
    vec3 there = world_at(screen, depth);
    float gap = min(distance(there, world), FARTHEST_BLUR), away = distance(F.cam_pos.xyz, world) + gap;
    return roughness * roughness * gap / max(away * F.rays.z, 1e-6);
}

// `through` = way_through(). Something in front of the glass must not show inside it, so
// a pixel that would find it looks straight ahead instead.
// `frosted` = the roughness of the glass itself, without marks and what widen_gloss() adds for bumps.
vec3 scene_behind(Surface s, vec3 through, float frosted) {
    vec2 here = on_screen(s.world), size = vec2(textureSize(uBehind, 0));
    vec2 per_pixel = vec2(dFdx(here.x), dFdy(here.y));      // the view may be a part of the picture
    vec2 straight = gl_FragCoord.xy / size;
    vec2 shift = on_screen(s.world + through) - here;
    vec2 at = straight + shift / per_pixel / size;
    vec2 inside = smoothstep(vec2(0.0), vec2(EDGE), min(at, 1.0 - at));
    shift *= inside.x * inside.y;
    at = straight + shift / per_pixel / size;

    float depth = textureLod(uBehindDepth, at, 0.0).r;
    if (depth > gl_FragCoord.z * (1.0 + GOES_IN_FRONT)) {
        shift = vec2(0.0);
        at = straight;
        depth = textureLod(uBehindDepth, at, 0.0).r;
    }
    if (frosted <= CLEAR_ROUGHNESS) return textureLod(uBehind, at, 0.0).rgb;
    return behind_blurred(at, blur_behind(s.world, here + shift, depth, frosted));
}
