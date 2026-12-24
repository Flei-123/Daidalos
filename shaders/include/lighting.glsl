// Lighting shared by every lit surface: cascaded sun shadow, punctual lights,
// ambient light (baked or a plain hemisphere), reflections and distance fog. Needs
// include/frame.glsl first.

#include "lamps.glsl"
#include "noise.glsl"
#include "area_lamps.glsl"
#include "baked_light.glsl"
#include "reflection_probes.glsl"
#include "fog.glsl"

layout(set = 0, binding = 1) uniform sampler2DArrayShadow uShadow;
layout(set = 0, binding = 4) uniform sampler2DArrayShadow uSpotShadow;
layout(constant_id = 0) const bool SPOT_SHADOWS = false;    // set per pipeline, see ScenePassBits
layout(constant_id = 3) const bool REFLECTION_PROBES = false;
layout(constant_id = 5) const bool HAZE = false;
layout(constant_id = 6) const bool GLASS = false;

const float PI = 3.14159265;

struct Surface {
    vec3 world;
    vec3 normal;
    vec3 albedo;
    float metallic;
    float roughness;
    float occlusion;
    vec3 light_map;       // uv and page, or NO_LIGHT_MAP
    float transparency;   // share of the light from behind that is let in
};

// A tent filter over 3x3 (radius 1) or 5x5 texels in 4 or 9 fetches: the
// hardware already compares and blends 2x2 texels per fetch, so placing and
// weighting the fetches between texels covers the same area without reading it
// again (I. Castano, "Shadow Mapping Summary", as used in The Witness).
float filtered_shadow(sampler2DArrayShadow map, vec2 uv, float texel, float layer, float ref, int radius) {
    vec2 st = uv / texel;
    vec2 base = floor(st + 0.5);
    vec2 f = st + 0.5 - base;
    base = (base - 0.5) * texel;

    vec2 weight[3], offset[3];
    int taps = 2;
    float total = 16.0;
    if (radius > 1) {
        weight[0] = 4.0 - 3.0 * f; weight[1] = vec2(7.0); weight[2] = 1.0 + 3.0 * f;
        offset[0] = (3.0 - 2.0 * f) / weight[0] - 2.0;
        offset[1] = (3.0 + f) / weight[1];
        offset[2] = f / weight[2] + 2.0;
        taps = 3;
        total = 144.0;
    } else {
        weight[0] = 3.0 - 2.0 * f; weight[1] = 1.0 + 2.0 * f;
        offset[0] = (2.0 - f) / weight[0] - 1.0;
        offset[1] = f / weight[1] + 1.0;
    }
    float s = 0.0;
    for (int y = 0; y < taps; ++y)
        for (int x = 0; x < taps; ++x)
            s += weight[x].x * weight[y].y *
                 texture(map, vec4(base + vec2(offset[x].x, offset[y].y) * texel, layer, ref));
    return s / total;
}

// Cascade selection by view depth. The cascade index is chosen from the
// distance to the camera rather than from the depth buffer, so it stays stable
// under a moving camera and costs one compare.
// The shadow term.
//
// Two biases, because there are two different errors to hide. The NORMAL
// OFFSET moves the lookup off the surface, along its normal, by about one
// shadow texel measured in WORLD units - that is what kills acne on a face lit
// at a glancing angle, where one texel of the map covers a long stretch of
// surface. It carries the whole load: with the offset alone and no depth bias
// at all, a floor lit at 9 degrees comes out clean, and without it 100% of
// that floor shadows itself (tests/test_shadow_contact.cpp [4]).
//
// The DEPTH bias only mops up what is left, and it is quoted as a LENGTH -
// a fraction of a texel, scaled by the slope - rather than as a constant in
// depth units. The difference is not cosmetic: the cascades have wildly
// different orthographic depth ranges, so the old constant 0.0012 was 7 cm of
// world in the near cascade and 1.7 METRES in the far one. A bias deeper than
// the caster is thick lifts the shadow off the ground entirely, which is how a
// plank 50 m away lost the first 1.3 m of its own shadow.
//
// Both the world size of a texel and the depth-per-metre are read out of the
// light matrix rather than passed in: for an orthographic projection the
// length of its first row is 2/width, so one texel is 2*texel_uv/length(row0)
// metres, and the length of its third row is 1/(far-near).
float shadow_factor(vec3 world, vec3 N, float ndl) {
    if (F.cam_pos.w < 0.5) return 1.0;
    float view_depth = length(F.cam_pos.xyz - world);
    int c = 0;
    if (view_depth > F.cascade_split.x) c = 1;
    if (view_depth > F.cascade_split.y) c = 2;

    float texel = F.sun_color.w;
    // How far the surface tilts away from the light. Clamped, or a face seen
    // exactly edge on pushes the sample point into the next county.
    float slope = clamp(sqrt(max(0.0, 1.0 - ndl * ndl)) / max(ndl, 0.12), 0.0, 3.0);

    vec3 p = vec3(0.0);
    bool inside = false;
    float world_per_texel = 0.0;    // metres covered by one shadow texel
    float depth_per_metre = 0.0;    // and what a metre along the light is worth in z
    for (int attempt = 0; attempt < 2 && !inside; ++attempt) {
        // Second attempt: the widest cascade, which is the only fallback that
        // can still contain the point.
        if (attempt == 1) c = 2;
        mat4 M = F.lightviewproj[c];
        vec3 row0 = vec3(M[0][0], M[1][0], M[2][0]);
        world_per_texel = 2.0 * texel / max(length(row0), 1e-6);
        // The third row is the depth row: its length is 1/(far-near) of this
        // cascade's orthographic box, which turns metres into depth units.
        depth_per_metre = length(vec3(M[0][2], M[1][2], M[2][2]));
        vec3 offset_world = world + N * world_per_texel * (1.0 + 2.0 * slope);

        vec4 lp = M * vec4(offset_world, 1.0);
        p = lp.xyz / lp.w;
        p.xy = p.xy * 0.5 + 0.5;
        inside = !(p.x < 0.002 || p.x > 0.998 || p.y < 0.002 || p.y > 0.998 || p.z > 1.0 || p.z < 0.0);
    }
    if (!inside) return 1.0;

    // The depth bias is a LENGTH, converted into depth units here - not a
    // constant in depth units. Those are not the same thing: 0.0012 of depth
    // is 7 cm in the near cascade and 1.7 METRES in the far one, and a bias
    // deeper than the caster is thick lifts the shadow clean off the ground.
    // What has to be covered is the depth a surface gains across ONE shadow
    // texel, so the bias is quoted in texels and scaled by the slope, which is
    // exactly what a slope scaled bias is - just done where the cascade's own
    // scale is known.
    float bias = world_per_texel * (0.25 + 1.0 * slope) * depth_per_metre;

    return filtered_shadow(uShadow, p.xy, texel, float(c), p.z - bias, int(F.quality.x));
}

// Where a point lies on the map of a spot light. false = nowhere, which is lit.
bool on_spot_map(vec3 at, int map, out vec3 place) {
    vec4 lp = F.spot_viewproj[map] * vec4(at, 1.0);
    place = lp.xyz / lp.w;
    place.xy = place.xy * 0.5 + 0.5;
    return lp.w > 0.0 && all(greaterThanEqual(place, vec3(0.0))) && all(lessThanEqual(place, vec3(1.0)));
}

// The shadow of a spot light. The receiver is moved instead of the depth: a
// length along the normal and towards the light means the same at any distance,
// which a constant in perspective depth does not.
float spot_shadow_factor(vec3 world, vec3 N, float ndl, vec3 to_light, float dist, int map) {
    float texel_world = F.spot_texel[map] * dist;
    float slope = clamp(sqrt(max(0.0, 1.0 - ndl * ndl)) / max(ndl, 0.12), 0.0, 3.0);
    vec3 at = world + N * texel_world * (1.0 + slope) + to_light * texel_world;
    vec3 p;
    if (!on_spot_map(at, map, p)) return 1.0;
    float texel = 1.0 / float(textureSize(uSpotShadow, 0).x);
    return filtered_shadow(uSpotShadow, p.xy, texel, float(map), p.z, int(F.quality.x));
}

#include "area_shadow.glsl"

float D_GGX(float ndh, float a) {
    float a2 = a * a;
    float d = ndh * ndh * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-7);
}
float V_Smith(float ndv, float ndl, float a) {
    float k = a * 0.5;
    return 0.5 / max(mix(ndv, 1.0, k) * mix(ndl, 1.0, k) * 2.0, 1e-6);
}
// Clamped: with the lamp right behind the camera rounding makes `u` larger than 1.
float fresnel_edge(float u) {
    float x = clamp(1.0 - u, 0.0, 1.0), x2 = x * x;
    return x2 * x2 * x;
}
vec3 F_Schlick(vec3 f0, float u) { return mix(f0, vec3(1.0), fresnel_edge(u)); }

vec3 hemisphere_light(vec3 dir) {
    return mix(F.ground_color.rgb, F.sky_color.rgb, clamp(dir.y * 0.5 + 0.5, 0.0, 1.0)) * F.sky_color.w;
}

// Everything that is neither the sun nor a lamp, as irradiance / pi.
vec3 ambient_light(Surface s) {
    if (has_light_map(s.light_map)) return map_light(s.light_map, s.normal);
    vec3 open = hemisphere_light(s.normal);
    if (!BAKED_LIGHT) return open;
    float inside;
    vec3 near = probe_light(s.world, s.normal, inside);
    return mix(open, near, inside);
}

// How much light from all around leaves a surface towards the camera (B. Karis,
// "Physically Based Shading on Mobile": a fit of the usual lookup table).
vec3 reflected_share(vec3 f0, float roughness, float ndv) {
    vec4 r = roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a004 = min(r.x * r.x, exp2(-9.28 * ndv)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

// Share of the light behind a surface that comes out on this side: what its two
// faces reflect does not.
float passing_light(Surface s) {
    if (!GLASS || s.transparency <= 0.0) return 0.0;
    float ndv = max(dot(s.normal, normalize(F.cam_pos.xyz - s.world)), 1e-4);
    return s.transparency * (1.0 - reflected_share(vec3(0.04), s.roughness, ndv).g);
}

// What a surface has to reflect along `dir`. Without a probe that is the
// ambient light; indoors the sky must not shine out of a polished floor.
vec3 surroundings(Surface s, vec3 dir, vec3 ambient) {
    vec3 plain = BAKED_LIGHT ? ambient : hemisphere_light(dir);
    if (!REFLECTION_PROBES) return plain;
    vec4 seen = probe_reflection(s.world, dir, s.roughness);
    return mix(plain, seen.rgb / max(seen.a, 1e-3), seen.a);
}

// Bumps smaller than a pixel would glitter: a mirror so uneven is a rough one.
// How much the normal turns from pixel to pixel is added to the roughness
// (Tokuyoshi and Kaplanyan, "Improved Geometric Specular Antialiasing").
void widen_gloss(inout Surface s) {
    vec3 across = dFdx(s.normal), down = dFdy(s.normal);
    float uneven = 0.25 * (dot(across, across) + dot(down, down));
    float a = s.roughness * s.roughness;
    s.roughness = sqrt(sqrt(min(a * a + min(2.0 * uneven, 0.18), 1.0)));
}

// All lamps, before the surface's own colours come in: those are the same for
// every lamp.
struct LampLight {
    vec3 diffuse;
    vec3 straight, grazing;     // highlights: times f0, and what Fresnel adds at the edge
};

// Share of an area lamp that a point sees: of its light, and of its reflection.
vec2 area_lamp_visible(Light lg, Surface s) {
    if (!SPOT_SHADOWS || lg.shadow_map < 0.5) return vec2(1.0);
    float turn = interleaved_noise(gl_FragCoord.xy + NOISE_PER_PICTURE * F.quality.w);
    return vec2(area_shadow_map(lg, s.world, s.normal, turn));
}

void add_area_lamp(Light lg, float dist2, Surface s, vec3 V, float ndv, inout LampLight sum) {
    if (dot(s.world - lg.position, lg.direction) <= 0.0) return;        // behind it
    AreaShare share = area_share(lg, s.world, s.normal, V, ndv, s.roughness);
    if (share.diffuse + share.straight + share.grazing <= 0.0) return;
    vec2 visible = area_lamp_visible(lg, s);
    vec3 radiance = lamp_radiance(lg) * lamp_window(lg, dist2);
    if (!(lg.baked > 0.5 && has_light_map(s.light_map))) sum.diffuse += radiance * (share.diffuse * visible.x);
    sum.straight += radiance * (share.straight * visible.y / PI);       // light_surface() multiplies by it again
    sum.grazing += radiance * (share.grazing * visible.y / PI);
}

// One loop over all of them - no clustering yet, which is fine up to a few
// dozen and honest about where the limit is. The count travels in
// cascade_split.w. Most lamps are out of reach or behind the surface, so that
// is decided before anything else is read or computed.
LampLight lamp_light(Surface s, vec3 V, float ndv, float a) {
    LampLight sum = LampLight(vec3(0.0), vec3(0.0), vec3(0.0));
    int light_count = int(F.cascade_split.w + 0.5);
    for (int li = 0; li < light_count; ++li) {
        vec3 to_light = gLights.items[li].position - s.world;
        float dist2 = dot(to_light, to_light), range = gLights.items[li].range, facing = dot(s.normal, to_light);
        if (dist2 >= range * range) continue;
        if (AREA_LAMPS && gLights.items[li].type == AREA_LAMP) {
            add_area_lamp(gLights.items[li], dist2, s, V, ndv, sum);
            continue;
        }
        if (facing <= 0.0) continue;
        Light lg = gLights.items[li];
        float dist = sqrt(max(dist2, 1e-8));
        to_light /= dist;
        float atten = lamp_falloff(lg, to_light, dist) / max(dist2, 0.01);
        if (atten <= 0.0001) continue;

        float ndl = facing / dist;
        vec3 radiance = lg.color * (lg.intensity * atten * ndl);
        if (SPOT_SHADOWS && lg.shadow_map > 0.5)
            radiance *= spot_shadow_factor(s.world, s.normal, ndl, to_light, dist, int(lg.shadow_map) - 1);
        vec3 H = normalize(to_light + V);
        float gloss = D_GGX(max(dot(s.normal, H), 0.0), a) * V_Smith(ndv, ndl, a);
        float edge = fresnel_edge(max(dot(V, H), 0.0));
        if (!(lg.baked > 0.5 && has_light_map(s.light_map))) sum.diffuse += radiance;
        sum.straight += radiance * (gloss * (1.0 - edge));
        sum.grazing += radiance * (gloss * edge);
    }
    return sum;
}

// Linear scene light leaving `s` towards the camera. `sun_visibility` returns
// the shadow term for the debug view.
vec3 light_surface(Surface s, out float sun_visibility) {
    vec3 N = s.normal;
    vec3 V = normalize(F.cam_pos.xyz - s.world);
    float ndv = max(dot(N, V), 1e-4);
    vec3 f0 = mix(vec3(0.04), s.albedo, s.metallic);
    vec3 diffuse_color = s.albedo * ((1.0 - s.metallic) * (GLASS ? 1.0 - s.transparency : 1.0));
    float a = s.roughness * s.roughness;

    vec3 L = normalize(F.sun_dir.xyz);
    float ndl = max(dot(N, L), 0.0);
    vec3 color = vec3(0.0);
    sun_visibility = 0.0;
    if (ndl * F.sun_dir.w > 0.0 || F.cam_pos.w > 1.5) {
        vec3 H = normalize(L + V);
        sun_visibility = shadow_factor(s.world, N, ndl);
        vec3 spec = F_Schlick(f0, max(dot(V, H), 0.0)) * (D_GGX(max(dot(N, H), 0.0), a) * V_Smith(ndv, ndl, a) * PI);
        color = (diffuse_color + spec) * F.sun_color.rgb * (F.sun_dir.w * ndl * sun_visibility);
    }
    LampLight lamps = lamp_light(s, V, ndv, a);
    color += diffuse_color * lamps.diffuse + (f0 * lamps.straight + lamps.grazing) * PI;

    vec3 ambient = ambient_light(s);
    color += diffuse_color * ambient * s.occlusion;
    color += surroundings(s, reflect(-V, N), ambient) * reflected_share(f0, s.roughness, ndv) * s.occlusion;
    return color;
}

// `cover` is how much of the pixel the colour stands for, 1 for anything solid.
vec3 apply_fog(vec3 color, vec3 world, float cover) {
    if (!HAZE) return color;
    vec3 way = world - F.cam_pos.xyz;
    float metres = max(length(way), 1e-4);
    return mix(F.fog_color.rgb * cover, color, clear_air(way / metres, metres));
}
