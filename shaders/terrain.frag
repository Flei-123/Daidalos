#version 450
#extension GL_GOOGLE_include_directive : require
// Four layers blended by the weight map, or with ALPINE snowy rock. The normal comes
// from the heightmap per pixel, so lighting does not change when the level of detail does.

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec2 vSample;

#include "include/frame.glsl"
#include "include/terrain.glsl"
#include "include/lighting.glsl"
#include "include/alpine_ground.glsl"

layout(constant_id = 14) const bool ALPINE = false;     // set per pipeline, see ScenePassBits

layout(set = 1, binding = 1) uniform sampler2D uWeights;
layout(set = 1, binding = 2) uniform sampler2D uNoise;     // tileable, one octave per channel
layout(set = 1, binding = 3) uniform sampler2D uLayer0;
layout(set = 1, binding = 4) uniform sampler2D uLayer1;    // rock: also projected from the side
layout(set = 1, binding = 5) uniform sampler2D uLayer2;
layout(set = 1, binding = 6) uniform sampler2D uLayer3;

layout(location = 0) out vec4 outColor;
#include "include/wet.glsl"

vec3 terrain_normal(vec2 p) {
    float hx = terrain_height(p + vec2(1.0, 0.0)) - terrain_height(p - vec2(1.0, 0.0));
    float hz = terrain_height(p + vec2(0.0, 1.0)) - terrain_height(p - vec2(0.0, 1.0));
    return normalize(vec3(-hx, 2.0 * T.origin.w, -hz));
}

Surface plain_ground() {
    Surface s;
    s.world = vWorld;
    s.metallic = 0.0;
    s.roughness = 0.95;
    s.occlusion = 1.0;
    s.light_map = NO_LIGHT_MAP;
    s.transparency = 0.0;
    return s;
}

Surface layered_ground(vec3 N) {
    vec4 w = textureLod(uWeights, (vSample + 0.5) / T.range.z, 0.0);
    w /= max(w.x + w.y + w.z + w.w, 1e-3);

    // cliffs are stretched to streaks by a top down projection
    vec2 top = vWorld.xz;
    vec2 side = abs(N.x) > abs(N.z) ? vWorld.zy : vWorld.xy;
    vec2 rock_uv = N.y < 0.7 ? side : top;

    vec3 c0 = T.layer[0].rgb * texture(uLayer0, top / T.tiles.x).rgb;
    vec3 c1 = T.layer[1].rgb * texture(uLayer1, rock_uv / T.tiles.y).rgb;
    vec3 c2 = T.layer[2].rgb * texture(uLayer2, top / T.tiles.z).rgb;
    vec3 c3 = T.layer[3].rgb * texture(uLayer3, top / T.tiles.w).rgb;

    // Two noise scales break up the flat colour and the tiling; on rock the
    // fine one is stretched sideways into strata.
    float broad = texture(uNoise, top / 97.0).r;
    float fine = texture(uNoise, top / 13.0).g;
    float strata = texture(uNoise, vec2(side.x / 41.0, vWorld.y / 9.0)).b;
    float grain = mix(fine, strata, w.y);

    Surface s = plain_ground();
    s.albedo = (c0 * w.x + c1 * w.y + c2 * w.z + c3 * w.w) * (0.45 + 0.6 * broad + 0.5 * grain);
    s.roughness = clamp(dot(w, vec4(T.layer[0].w, T.layer[1].w, T.layer[2].w, T.layer[3].w)), 0.045, 1.0);
    // bend the normal by the noise slope: relief without a normal map per layer
    vec2 slope = vec2(dFdx(grain), dFdy(grain));
    s.normal = normalize(N + (F.cam_right.xyz * -slope.x + F.cam_up.xyz * slope.y) * (0.5 + 0.8 * w.y));
    return s;
}

Surface snowy_rock(vec3 N) {
    AlpineGround g = alpine_ground(vWorld, N, F.rays.z * distance(F.cam_pos.xyz, vWorld));
    Surface s = plain_ground();
    s.albedo = g.albedo;
    s.normal = g.normal;
    return s;
}

void main() {
    vec3 N = terrain_normal(vSample);
    Surface s = ALPINE ? snowy_rock(N) : layered_ground(N);

    make_wet(s, N);
    widen_gloss(s);

    float sh;
    vec3 color = apply_fog(light_surface(s, sh), vWorld, 1.0);
    if (F.cam_pos.w > 1.5) color = vec3(sh);
    outColor = vec4(color, 1.0);
}
