#version 460
// Fills the live probe grid (src/rhi_vulkan_bounce.cpp): one fragment is one
// probe, its three colour outputs are what include/baked_light.glsl reads, the
// fourth what stands around it. A ray that hits is lit like any surface, the
// probes of the last pass included, which gives further bounces.
#extension GL_GOOGLE_include_directive : require

#include "include/frame.glsl"
#include "include/lighting.glsl"

layout(push_constant) uniform Push {
    int round;          // turns the ray directions
    int fresh;          // the old grid is not to be used, not even for bounces
    float keep;         // share of the old value of a probe that stays
    int rays;
} P;

layout(location = 0) out vec4 oRed;
layout(location = 1) out vec4 oGreen;
layout(location = 2) out vec4 oBlue;
layout(location = 3) out vec4 oWalls;

const float GOLDEN_ANGLE = 2.39996323;
// relative change of a probe's mean light: below the first it is noise of the rays
const float CHANGE_NOISE = 0.1, CHANGE_REAL = 0.3;
const float BURIED = 0.2;       // share of back sides that means "inside a wall", as in the baker

// Spread evenly over the sphere, shifted each round so the rounds fill each other's gaps.
vec3 probe_direction(int i) {
    vec2 turn = fract(0.5 + float(P.round) * vec2(0.7548776662, 0.5698402910));
    float z = 1.0 - 2.0 * (float(i) + turn.x) / float(P.rays);
    float side = sqrt(max(1.0 - z * z, 0.0)), angle = float(i) * GOLDEN_ANGLE + turn.y * 2.0 * PI;
    return vec3(side * cos(angle), z, side * sin(angle));
}

// Distance to the nearest thing within a spacing, in 15ths of it.
int wall_code(vec3 at, vec3 way, float spacing) {
    RayHit hit = walk_scene(at, way, spacing, false);
    return hit.instance == NOBODY ? 15 : int(clamp(hit.dist / spacing, 0.0, 1.0) * 14.0);
}

vec3 walls_around(vec3 at, float spacing) {
    vec3 packed_walls;
    for (int a = 0; a < 3; ++a) {
        vec3 way = vec3(0.0);
        way[a] = 1.0;
        packed_walls[a] = float(wall_code(at, way, spacing) + 16 * wall_code(at, -way, spacing));
    }
    return packed_walls;
}

bool met_from_behind(RayHit hit, vec3 dir) {
    RayTriangle t = gRayTriangles.items[hit.triangle];
    return dot(ray_normal_to_world(gRayInstances.items[hit.instance], cross(t.b - t.a, t.c - t.a)), dir) > 0.0;
}

vec3 light_from(vec3 from, vec3 dir, RayHit hit) {
    vec3 glow;
    float lit, visibility;
    Surface s = ray_surface(hit, from, dir, hit.dist * sqrt(4.0 * PI / float(P.rays)), glow, lit);
    s.roughness = 1.0;      // a probe cannot tell where a highlight came from, it only makes noise
    vec3 V = -dir, f0 = mix(vec3(0.04), s.albedo, s.metallic);
    vec3 ambient = P.fresh != 0 && !has_light_map(s.light_map) ? vec3(0.0) : ambient_light(s);
    float ndv = max(dot(s.normal, V), 1e-4);
    return glow + lit * lit_directly(s, V, ndv, f0, ambient, 1, visibility);
}

// What no ray meets. A painted sky is not the light it gives, a photographed one is.
vec3 open_sky(vec3 dir) { return F.sky_picture.x > 0.0 ? sky_radiance(dir, false) : hemisphere_light(dir); }

void main() {
    float spacing = F.probe_scale.w;
    ivec3 count = ivec3(F.probe_scale.xyz + 0.5), first = ivec3(floor(F.probe_origin.xyz / spacing + 0.5));
    ivec2 px = ivec2(gl_FragCoord.xy);
    ivec3 slot = ivec3(px.x, px.y % count.y, px.y / count.y);
    ivec3 cell = first + probe_slot(slot - first, count);
    vec3 at = (vec3(cell) + 0.5) * spacing;

    two_sided_rays = true;
    vec3 walls = walls_around(at, spacing);
    vec4 sum[3] = vec4[3](vec4(0.0), vec4(0.0), vec4(0.0));
    int behind = 0;
    for (int i = 0; i < P.rays; ++i) {
        vec3 dir = probe_direction(i);
        RayHit hit = walk_scene(at, dir, MISSED, false);
        vec3 light = vec3(0.0);
        if (hit.instance == NOBODY) light = open_sky(dir);
        else if (met_from_behind(hit, dir)) ++behind;
        else light = light_from(at, dir, hit);
        for (int c = 0; c < 3; ++c) sum[c] += light[c] * vec4(dir, 1.0);
    }

    int tag = probe_tag(cell, count);
    bool same = P.fresh == 0 && int(texelFetch(uProbes[3], slot, 0).w + 0.5) >> 1 == tag;
    float keep = same ? P.keep : 0.0;
    // Where the light has changed much, smoothing would only make it late: a lamp
    // switched off has to fade through several bounces as it is.
    if (keep > 0.0) {
        float now = (sum[0].w + sum[1].w + sum[2].w) / float(P.rays);
        float before = texelFetch(uProbes[0], slot, 0).w + texelFetch(uProbes[1], slot, 0).w + texelFetch(uProbes[2], slot, 0).w;
        keep *= 1.0 - smoothstep(CHANGE_NOISE, CHANGE_REAL, abs(now - before) / max(max(now, before), 1e-3));
    }
    for (int c = 0; c < 3; ++c) sum[c] /= float(P.rays);
    // not mix() with keep 0: what a slot held before may be anything, also not a number
    if (keep > 0.0) {
        sum[0] = mix(sum[0], texelFetch(uProbes[0], slot, 0), keep);
        sum[1] = mix(sum[1], texelFetch(uProbes[1], slot, 0), keep);
        sum[2] = mix(sum[2], texelFetch(uProbes[2], slot, 0), keep);
    }
    oRed = sum[0];
    oGreen = sum[1];
    oBlue = sum[2];
    oWalls = vec4(walls, float(2 * tag + (float(behind) > BURIED * float(P.rays) ? 1 : 0)));
}
