#version 460
#extension GL_GOOGLE_include_directive : require
// Four layers blended by the weight map: flat ground, rock, shore, patches. Rock breaks
// into walls and ledges, layer 3 grows on those, and snow lies on everything that is
// level enough. The normal comes from the heightmap per pixel, so lighting does not
// change when the level of detail does.

layout(location = 0) in vec3 vWorld;
layout(location = 1) in vec2 vSample;

layout(constant_id = 14) const bool DETAILED = false;     // set per pipeline, see ScenePassBits

#include "include/frame.glsl"
#include "include/terrain.glsl"
#include "include/lighting.glsl"
#include "include/ground_maps.glsl"
#include "include/broken_rock.glsl"

layout(set = 1, binding = 1) uniform sampler2D uWeights;
layout(set = 1, binding = 2) uniform sampler2D uNoise;     // tileable, one octave per channel

layout(location = 0) out vec4 outColor;
#include "include/decals.glsl"
#include "include/wet.glsl"

const float BARELY = 0.004;             // a layer with less is not read
const float INTERLOCK = 0.35;           // how far the high parts of a layer reach into the next
const vec3 CLEFT = vec3(0.07, 0.08, 0.11);  // what a cleft leaves of the rock's colour
const float DRIFT = 0.25;               // share of the rock's relief that still shows in snow

vec3 terrain_normal(vec2 p) {
    float hx = terrain_height(p + vec2(1.0, 0.0)) - terrain_height(p - vec2(1.0, 0.0));
    float hz = terrain_height(p + vec2(0.0, 1.0)) - terrain_height(p - vec2(0.0, 1.0));
    return normalize(vec3(-hx, 2.0 * T.origin.w, -hz));
}

// Shares of the layers, broken up by how high each stands there.
vec4 interlocked(vec4 w, vec4 high) {
    vec4 top = w + high * INTERLOCK * step(BARELY, w);
    float limit = max(max(top.x, top.y), max(top.z, top.w)) - INTERLOCK;
    vec4 b = max(top - limit, 0.0) * step(BARELY, w);
    return b / (b.x + b.y + b.z + b.w);
}

struct Ground {
    vec3 albedo, climb;
    float roughness, occlusion;
};

Ground layered_ground(vec4 w, GroundPoint p, BrokenRock rock) {
    GroundMaps m[4];
    vec4 high = vec4(0.0);
    for (int i = 0; i < 4; ++i) m[i] = GroundMaps(vec3(0.0), vec3(0.0), 1.0, 1.0);
    if (w.x > BARELY) m[0] = read_layer(0, uMaps[0], uMaps[1], uMaps[2], p);
    if (w.y > BARELY) m[1] = read_layer(1, uMaps[3], uMaps[4], uMaps[5], p);
    if (w.z > BARELY) m[2] = read_layer(2, uMaps[6], uMaps[7], uMaps[8], p);
    if (w.w > BARELY) m[3] = read_layer(3, uMaps[9], uMaps[10], uMaps[11], p);
    m[1].color *= mix(vec3(1.0), CLEFT, T.rock.y * (1.0 - rock.tone));
    m[1].climb += rock.climb;

    // Two noise scales break up the flat colour; on rock the fine one lies in strata.
    float broad = 0.5 * (textureGrad(uNoise, p.at.xz / 97.0, p.dx.xz / 97.0, p.dy.xz / 97.0).r +
                         textureGrad(uNoise, p.at.xz / 613.0, p.dx.xz / 613.0, p.dy.xz / 613.0).r);
    vec4 fine = textureGrad(uNoise, p.at.xz / 13.0, p.dx.xz / 13.0, p.dy.xz / 13.0);
    vec2 side = vec2((p.at.x + p.at.z) / 41.0, p.at.y / 9.0);
    float strata = textureGrad(uNoise, side, vec2((p.dx.x + p.dx.z) / 41.0, p.dx.y / 9.0),
                               vec2((p.dy.x + p.dy.z) / 41.0, p.dy.y / 9.0)).b;

    for (int i = 0; i < 4; ++i) high[i] = 0.5 * (m[i].occlusion + fine[i]);
    vec4 b = interlocked(w, high);
    Ground g = Ground(vec3(0.0), vec3(0.0), 0.0, 0.0);
    for (int i = 0; i < 4; ++i) {
        g.albedo += b[i] * m[i].color;
        g.climb += b[i] * m[i].climb;
        g.roughness += b[i] * m[i].roughness;
        g.occlusion += b[i] * m[i].occlusion;
    }
    g.albedo *= 0.45 + 0.6 * broad + 0.5 * mix(fine.g, strata, b.y);
    return g;
}

float snow_cover(float ledge, float patches, float height) {
    float high = (patches * 500.0 + height - T.snow_line.x) / (T.snow_line.y - T.snow_line.x);
    return T.snow.w * ledge * mix(T.snow_line.z, 1.0, clamp(high, 0.0, 1.0));
}

void main() {
    vec3 N = terrain_normal(vSample);
    GroundPoint p = ground_point(vWorld, N);
    float pixel = F.rays.z * distance(F.cam_pos.xyz, vWorld);

    vec4 w = textureLod(uWeights, (vSample + 0.5) / T.range.z, 0.0);
    w /= max(w.x + w.y + w.z + w.w, 1e-3);
    BrokenRock rock = BrokenRock(vec3(0.0), 1.0);
    if (DETAILED && w.y > BARELY && T.rock.x + T.rock.y > 0.0) rock = broken_rock(vWorld, pixel);

    // What is level enough holds something. Smooth layers are as level as the land.
    float patches = T.snow.w + T.growth.x > 0.0 ? ledge_patches(vWorld, pixel) : 0.5;
    vec3 broken = leaned(N, rock.climb * w.y);
    float ledge = clamp((patches * 0.75 + broken.y - T.rock.z) / 0.13, 0.0, 1.0);
    float grown = w.y * T.growth.x * ledge * clamp((T.growth.y - vWorld.y) / 200.0 + patches, 0.0, 1.0);
    w.y -= grown;
    w.w += grown;

    Ground g = layered_ground(w, p, rock);
    float snow = snow_cover(ledge, patches, vWorld.y);

    Surface s;
    s.world = vWorld;
    s.metallic = 0.0;
    s.roughness = clamp(mix(g.roughness, 0.95, snow), 0.045, 1.0);
    s.occlusion = mix(g.occlusion, 1.0, snow);
    s.light_map = NO_LIGHT_MAP;
    s.transparency = 0.0;
    s.translucency = 0.0;
    s.albedo = mix(g.albedo, T.snow.rgb, snow);
    s.normal = leaned(N, g.climb * mix(1.0, DRIFT, snow));

    lay_decals(s, N, 0u);
    make_wet(s, N);
    widen_gloss(s);

    float sh;
    vec3 color = apply_fog(light_surface(s, sh), vWorld, 1.0);
    if (F.cam_pos.w > 1.5) color = vec3(sh);
    outColor = vec4(color, 1.0);
}
