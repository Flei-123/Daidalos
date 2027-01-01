// Lighting shared by every lit surface: cascaded sun shadow, punctual lights,
// ambient light (baked or a plain hemisphere), reflections and distance fog. Needs
// include/frame.glsl first. With RAYS a surface reflects what rays find there, lit
// by the same code.

#include "lamps.glsl"
#include "noise.glsl"
#include "hemisphere.glsl"
#include "area_lamps.glsl"
#include "baked_light.glsl"
#include "reflection_probes.glsl"
#include "fog.glsl"
#include "sky.glsl"
#include "rays.glsl"
#include "ray_sampling.glsl"
#include "living.glsl"

layout(constant_id = 3) const bool REFLECTION_PROBES = false;   // set per pipeline, see ScenePassBits
layout(constant_id = 5) const bool HAZE = false;
layout(constant_id = 6) const bool GLASS = false;

const float PI = 3.14159265;

const int RAY_USES = 64;                // numbers of ray_random() per bounce

struct Surface {
    vec3 world;
    vec3 normal;
    vec3 albedo;
    float metallic;
    float roughness;
    float occlusion;
    vec3 light_map;       // uv and page, or NO_LIGHT_MAP
    float transparency;   // share of the light from behind that is let in
    float translucency;   // share of the sun's scattered light that leaves on the other side: leaves
    Living living;
};

#include "ray_surface.glsl"

#include "smoke_shadow.glsl"
#include "shadow_maps.glsl"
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

// How bright the highlight of a lamp towards L is, without Fresnel.
float gloss_towards(Surface s, vec3 H, float ndv, float ndl, float a) {
    float ndh = max(dot(s.normal, H), 0.0);
    if (LIVING && s.living.kind == HAIR) return s.living.sheen * strand_gloss(s.living.strand, s.normal, H, a);
    float gloss = D_GGX(ndh, a) * V_Smith(ndv, ndl, a);
    if (!LIVING || s.living.kind != SKIN) return gloss;
    float film = a * SECOND_LOBE * SECOND_LOBE;
    return mix(gloss, D_GGX(ndh, film) * V_Smith(ndv, ndl, film), SECOND_SHARE);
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
// "Physically Based Shading on Mobile": a fit of the usual lookup table). A sixth
// too dark at a low angle: rays, which stand beside area lamps, take the table.
vec3 reflected_share(vec3 f0, float roughness, float ndv) {
    if (RAYS) {
        vec2 share = gloss_share(roughness, ndv);
        return f0 * (share.x - share.y) + share.y;
    }
    vec4 r = roughness * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a004 = min(r.x * r.x, exp2(-9.28 * ndv)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
    return f0 * ab.x + ab.y;
}

// What glass does not let through it mostly swallows. Only what is hardly clear at all is
// milky and scatters light of its own: on clear glass that would lie over everything
// behind it like a veil.
const float MILKY = 0.5, CLEAR = 0.85;      // transparency
float scattering_share(float transparency) {
    return (1.0 - transparency) * (1.0 - smoothstep(MILKY, CLEAR, transparency));
}

bool scatters(Surface s) { return !GLASS || scattering_share(s.transparency) > 0.0; }

// Share of the light behind a surface that comes out on this side: what its two
// faces reflect does not.
float passing_light(Surface s) {
    if (!GLASS || s.transparency <= 0.0) return 0.0;
    float ndv = max(dot(s.normal, normalize(F.cam_pos.xyz - s.world)), 1e-4);
    return s.transparency * (1.0 - reflected_share(vec3(0.04), s.roughness, ndv).g);
}

const float SHOWS_SKY = 0.4;        // roughness

// What a surface has to reflect along `dir`. Without a probe that is the
// ambient light; indoors the sky must not shine out of a polished floor.
vec3 surroundings(Surface s, vec3 dir, vec3 ambient) {
    vec3 plain = BAKED_LIGHT ? ambient : hemisphere_light(dir);
    // a painted sky is not the light it gives: what is smooth enough shows it
    if (PAINTED_SKY && !BAKED_LIGHT && s.roughness < SHOWS_SKY)
        plain = mix(sky_radiance(dir, false), plain, smoothstep(0.0, SHOWS_SKY, s.roughness));
    if (!REFLECTION_PROBES) return plain;
    vec4 seen = probe_reflection(s.world, dir, s.roughness);
    return mix(plain, seen.rgb / max(seen.a, 1e-3), seen.a);
}

// What a ray sees that hits nothing. A probe also knows what no ray finds:
// terrain and water.
vec3 beyond_scene(vec3 from, vec3 dir) {
    vec3 open = F.rays.y > 0.5 ? sky_radiance(dir, false) : hemisphere_light(dir);
    if (!REFLECTION_PROBES) return open;
    vec4 seen = probe_reflection(from, dir, 0.0);
    return mix(open, seen.rgb / max(seen.a, 1e-3), seen.a);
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

// Where `dir` meets the lamp's plane, as lamp_point() takes it: beyond 1 it misses the lamp.
vec2 lamp_met(AreaLamp lg, vec3 from, vec3 dir) {
    float ahead = dot(lg.position - from, lg.direction) / min(dot(dir, lg.direction), -1e-3);
    vec3 at = from + dir * max(ahead, 0.0) - lg.position;
    return vec2(dot(at, lg.right) / lg.half_width, dot(at, lg.up) / lg.half_height);
}

// How much the surface mirrors of one point of the lamp, compared with its others.
float shine_of_point(AreaLamp lg, vec3 from, Surface s, vec3 V, vec2 at) {
    vec3 way = lamp_point(lg, at) - from;
    float dist2 = max(dot(way, way), 1e-6);
    vec3 L = way / sqrt(dist2);
    float ndl = max(dot(s.normal, L), 0.0), a = s.roughness * s.roughness;
    return D_GGX(max(dot(s.normal, normalize(L + V)), 0.0), a) * ndl * max(-dot(L, lg.direction), 0.0) / dist2;
}

const int MIRROR_TRIES = 4, POINT_TRIES = 8;
const vec2 NEXT_TRY = vec2(0.8566748838, 0.7338918566);     // not the steps of ray_random(): those are the next pictures

// A point of the lamp, each as often as the surface mirrors light of it: mirrored
// directions as long as they miss, and when the lamp fills too little of the shine
// for that, one of a few points by weight. Taking the nearest point of the lamp
// for a miss would send every ray to its edge and draw a hard shadow there.
vec2 lamp_point_shining(AreaLamp lg, vec3 from, Surface s, vec3 V, vec2 u, float pick) {
    for (int i = 0; i < MIRROR_TRIES; ++i) {
        vec2 at = lamp_met(lg, from, glossy_direction(s.normal, V, s.roughness, fract(u + float(i) * NEXT_TRY)));
        if (max(abs(at.x), abs(at.y)) <= 1.0) return at;
    }
    vec2 picked = clamp(lamp_met(lg, from, reflect(-V, s.normal)), -1.0, 1.0);
    float sum = 0.0;
    for (int i = 0; i < POINT_TRIES; ++i) {
        vec2 at = fract(u + float(i) * NEXT_TRY) * 2.0 - 1.0;
        float shine = shine_of_point(lg, from, s, V, at);
        if (shine <= 0.0) continue;
        sum += shine;
        float chance = shine / sum;
        if (pick < chance) { picked = at; pick /= chance; }
        else pick = (pick - chance) / max(1.0 - chance, 1e-6);
    }
    return picked;
}

vec2 lamp_seen_by_rays(AreaLamp lg, Surface s, vec3 V, bool shines, int use) {
    vec3 from = ray_start(s.world, s.normal);
    vec2 u = ray_random(use);
    vec2 at = u * 2.0 - 1.0;
    // half of a lamp may be below the surface's own horizon
    if (dot(lamp_point(lg, at) - from, s.normal) <= 0.0) at = -at;
    float lights = ray_reaches(from, lamp_point(lg, at)) ? 1.0 : 0.0;
    if (!shines) return vec2(lights, 0.0);
    at = lamp_point_shining(lg, from, s, V, u.yx, ray_random(use + RAY_USES / 2).x);
    return vec2(lights, ray_reaches(from, lamp_point(lg, at)) ? 1.0 : 0.0);
}

// Share of an area lamp that a point sees: of its light, and of its reflection.
vec2 area_lamp_visible(Light lg, AreaLamp area, Surface s, vec3 V, bool shines, int use) {
    if (RAYS) return lg.shadow_map == 0.0 ? vec2(1.0) : lamp_seen_by_rays(area, s, V, shines, use);
    if (!SPOT_SHADOWS || lg.shadow_map < 0.5) return vec2(1.0);
    float turn = interleaved_noise(gl_FragCoord.xy + NOISE_PER_PICTURE * F.quality.w);
    return vec2(area_shadow_map(lg, area, s.world, s.normal, turn));
}

const float FAINT_SHINE = 1e-4;     // no ray is worth it

// The highlight of light that arrives as `arriving` from towards L.
void add_shine(Surface s, vec3 V, vec3 L, vec3 arriving, float ndv, float ndl, float a, inout LampLight sum) {
    vec3 H = normalize(L + V);
    float gloss = gloss_towards(s, H, ndv, ndl, a);
    float edge = fresnel_edge(max(dot(V, H), 0.0));
    if (LIVING) edge = edge_left(s.living, edge);
    sum.straight += arriving * (gloss * (1.0 - edge));
    sum.grazing += arriving * (gloss * edge);
}

void add_area_lamp(Light lg, float dist2, Surface s, vec3 V, float ndv, int use, inout LampLight sum) {
    if (dot(s.world - lg.position, lg.direction) <= 0.0) return;        // behind it
    AreaLamp area = area_lamp(lg);
    AreaShare share = area_share(area, lg.type != UNMIRRORED_AREA_LAMP, s.world, s.normal, V, ndv, s.roughness);
    if (share.diffuse + share.straight + share.grazing <= 0.0) return;
    bool shines = share.straight + share.grazing > FAINT_SHINE;
    if (!shines && !scatters(s)) return;        // clear glass beside the shine: a soft shadow of nothing
    vec2 visible = area_lamp_visible(lg, area, s, V, shines, use);
    vec3 radiance = lamp_radiance(lg, area) * lamp_window(lg, dist2);
    if (!(lg.baked > 0.5 && has_light_map(s.light_map))) sum.diffuse += radiance * (share.diffuse * visible.x);
    if (LIVING && s.living.kind == HAIR) {
        // an area mirrors in a surface, not in a bundle of strands: those gleam from its middle
        vec3 L = normalize(lg.position - s.world);
        add_shine(s, V, L, radiance * (share.diffuse * visible.x), ndv, max(dot(s.normal, L), 0.0), s.roughness * s.roughness, sum);
        return;
    }
    float seen = LIVING ? glint_seen(s.living, visible.y) : visible.y;
    sum.straight += radiance * (share.straight * seen / PI);       // light_surface() multiplies by it again
    sum.grazing += radiance * (share.grazing * seen / PI);
}

#include "lamp_glass.glsl"

// A point lamp reaches everything around it: the wide filter costs a picture 0.6 ms for
// each, the one the hardware has 0.1 ms (RTX 3060, 1080p).
int shadow_blur(Light lg) { return lg.type > 0.5 ? int(F.quality.x) : 0; }

// Of the lamps of a cell many are still out of reach or behind the surface, so that is
// decided before anything else is read or computed.
// `use` is the first number of ray_random() that is free.
LampLight lamp_light(Surface s, vec3 V, float ndv, float a, int use) {
    LampLight sum = LampLight(vec3(0.0), vec3(0.0), vec3(0.0));
    int cell = lamp_cell(s.world);
    for (int li = next_lamp(cell, 0); li >= 0; li = next_lamp(cell, li + 1)) {
        vec3 to_light = gLights.items[li].position - s.world;
        float dist2 = dot(to_light, to_light), range = gLights.items[li].range, facing = dot(s.normal, to_light);
        if (dist2 >= range * range) continue;
        if (AREA_LAMPS && gLights.items[li].type >= AREA_LAMP) {
            add_area_lamp(gLights.items[li], dist2, s, V, ndv, use + li, sum);
            continue;
        }
        if (facing <= 0.0 && !LIVING) continue;
        Light lg = gLights.items[li];
        float dist = sqrt(max(dist2, 1e-8));
        to_light /= dist;
        float atten = lamp_falloff(lg, to_light, dist) / max(dist2, 0.01);
        if (atten <= 0.0001) continue;
        atten *= lamp_glass(lg, to_light);

        float cosine = facing / dist, ndl = LIVING ? max(cosine, 0.0) : cosine, visible = 1.0;
        vec3 radiance = lg.color * (lg.intensity * atten * ndl);
        if (SPOT_SHADOWS && lg.shadow_map > 0.5) {
            vec3 from = LIVING ? entry_point(s.living, s.world, s.normal, to_light, cosine) : s.world;
            visible = lamp_shadow_factor(from, s.normal, ndl, to_light, dist, lamp_map(lg, to_light), shadow_blur(lg));
            radiance *= LIVING ? glint_seen(s.living, visible) : visible;
        }
        if (!(lg.baked > 0.5 && has_light_map(s.light_map)))
            sum.diffuse += LIVING ? lg.color * (lg.intensity * atten) * soft_cosine(s.living, cosine) * shadow_tint(s.living, visible) : radiance;
        add_shine(s, V, to_light, radiance, ndv, ndl, a, sum);
    }
    return sum;
}

const int BOUNCES = 2;                  // mirrors in mirrors
// A ray is worth its time by the share of the light it brings, and less for a dull
// surface, which only blurs what it finds. Below NOT_WORTH the reflection box or
// the ambient light has to do: matt walls and cloth are most of a room, and a
// graphics card took forty times as long to give them reflections nobody sees.
const float NOT_WORTH = 0.01, WORTH = 0.02;
const float CERTAIN = 0.1;              // from here on every frame of a gathered picture sends its own
const float FARTHEST_SUN_BLOCKER = 1000.0;

// `seen` = by the camera itself: the cascades of the sun's map lie around what it sees.
float sun_shadow(Surface s, vec3 L, float ndl, bool seen) {
    if (!RAYS || seen) return shadow_factor(s.world, s.normal, ndl);
    if (F.cam_pos.w < 0.5) return 1.0;
    return walk_scene(ray_start(s.world, s.normal), L, FARTHEST_SUN_BLOCKER, true).instance == NOBODY ? 1.0 : 0.0;
}

// Leaves of a twig lie all ways: their gloss never adds up to a mirror, least of all
// where one flat card stands for them.
const float GLOSS_OF_LEAVES = 0.15;
const float GLOSS_OF_HAIR = 0.22;       // strands throw what is around them all ways
float gloss_left(Surface s) {
    if (LIVING && s.living.kind == HAIR) return GLOSS_OF_HAIR * s.living.sheen;
    return s.translucency > 0.0 ? GLOSS_OF_LEAVES : 1.0;
}

// Leaves are closed bodies: their own far side, that close, is not in the way.
const float LEAF_THICKNESS = 0.1;       // metres

// Light of the sun that falls on the back of a leaf and comes out of its front.
vec3 light_through(Surface s, vec3 L, bool seen) {
    float behind = -dot(s.normal, L);
    if (s.translucency * F.sun_dir.w <= 0.0 || behind <= 0.0) return vec3(0.0);
    Surface back = s;
    back.normal = -s.normal;
    back.world += L * LEAF_THICKNESS;
    return s.albedo * F.sun_color.rgb * (F.sun_dir.w * s.translucency * behind * sun_shadow(back, L, behind, seen));
}

// The sun, the lamps and the light from all around, as `s` throws it towards V
// without mirroring anything. `sun_visibility` is the shadow term for the debug view.
vec3 lit_directly(Surface s, vec3 V, float ndv, vec3 f0, vec3 ambient, int bounce, out float sun_visibility) {
    vec3 N = s.normal;
    vec3 diffuse_color = s.albedo * ((1.0 - s.metallic) * (GLASS ? scattering_share(s.transparency) : 1.0));
    if (LIVING) diffuse_color *= nap(s.living, ndv);
    float a = s.roughness * s.roughness;

    vec3 L = normalize(F.sun_dir.xyz);
    float cosine = dot(N, L), ndl = max(cosine, 0.0);
    vec3 color = vec3(0.0);
    sun_visibility = 0.0;
    if ((LIVING ? 1.0 : ndl) * F.sun_dir.w > 0.0 || F.cam_pos.w > 1.5) {
        vec3 H = normalize(L + V);
        Surface entry = s;
        if (LIVING) entry.world = entry_point(s.living, s.world, N, L, cosine);
        sun_visibility = sun_shadow(entry, L, ndl, bounce == 0);
        float edge = fresnel_edge(max(dot(V, H), 0.0));
        vec3 spec = mix(f0, vec3(1.0), LIVING ? edge_left(s.living, edge) : edge) * (gloss_towards(s, H, ndv, ndl, a) * PI);
        spec *= gloss_left(s) * (LIVING ? gleam_left(s.living, ndv) : 1.0);
        if (LIVING) color = (diffuse_color * soft_cosine(s.living, cosine) * shadow_tint(s.living, sun_visibility) +
                             spec * (ndl * sun_visibility)) * F.sun_color.rgb * F.sun_dir.w;
        else color = (diffuse_color * (1.0 - s.translucency) + spec) * F.sun_color.rgb * (F.sun_dir.w * ndl * sun_visibility);
    }
    color += light_through(s, L, bounce == 0);
    LampLight lamps = lamp_light(s, V, ndv, a, bounce * RAY_USES + 1);
    color += diffuse_color * lamps.diffuse + (f0 * lamps.straight + lamps.grazing) * (LIVING ? PI * gleam_left(s.living, ndv) : PI);
    if (LIVING) return color + diffuse_color * light_around(s.living, ambient) * occlusion_tint(s.living, s.occlusion);
    return color + diffuse_color * ambient * s.occlusion;
}

// Linear scene light leaving `s` towards the camera. A surface mirrors its
// surroundings; with RAYS that is the next surface, which is lit in turn.
vec3 light_along_ray(Surface s, out float sun_visibility) {
    vec3 V = normalize(F.cam_pos.xyz - s.world);
    vec3 color = vec3(0.0), passed = vec3(1.0);     // `passed`: the share that arrives of what comes next
    for (int bounce = 0;; ++bounce) {
        float ndv = max(dot(s.normal, V), 1e-4), visibility;
        vec3 f0 = mix(vec3(0.04), s.albedo, s.metallic), ambient = ambient_light(s);
        color += passed * lit_directly(s, V, ndv, f0, ambient, bounce, visibility);
        if (bounce == 0) sun_visibility = visibility;
        passed *= reflected_share(f0, s.roughness, ndv) * (s.occlusion * gloss_left(s) * (LIVING ? gleam_left(s.living, ndv) : 1.0));

        float worth = max(max(passed.r, passed.g), passed.b) * (1.0 - s.roughness);
        float traced = RAYS && bounce < BOUNCES ? F.rays.x * smoothstep(NOT_WORTH, WORTH, worth) : 0.0;
        if (traced < 1.0) color += passed * (1.0 - traced) * surroundings(s, reflect(-V, s.normal), ambient);
        if (!RAYS || traced <= 0.0) return color;
        passed *= traced;
        float frames = floor(1.0 / F.shutter.w + 0.5);
        float senders = clamp(ceil(worth / CERTAIN * frames), min(SAMPLES_TOGETHER, frames), frames);
        if (!sends_for_all(senders, frames, bounce * RAY_USES + RAY_USES - 1)) return color;
        passed *= frames / senders;

        vec3 dir = glossy_direction(s.normal, V, s.roughness, ray_random(bounce * RAY_USES));
        vec3 from = ray_start(s.world, s.normal);
        RayHit hit = walk_scene(from, dir, MISSED, false);
        if (hit.instance == NOBODY) return color + passed * beyond_scene(s.world, dir);

        vec3 glow;
        float lit, dull = s.roughness;
        float bundle = F.rays.z * distance(F.cam_pos.xyz, s.world) + hit.dist * (F.rays.z + dull * dull);
        s = ray_surface(hit, from, dir, bundle, glow, lit);
        // The bright spot of a lamp on something polished, found by one ray in hundreds,
        // is a glaring dot in a dull mirror; blurred as the mirror blurs it every ray
        // finds a little of it (A. Kaplanyan and C. Dachsbacher, "Path Space Regularization").
        s.roughness = max(s.roughness, dull);
        V = -dir;
        Air air = HAZE ? air_between(from, dir, hit.dist) : Air(1.0, vec3(0.0));
        color += passed * (glow * air.clear + air.glow);
        passed *= air.clear * lit;
    }
}

vec3 light_surface(Surface s, out float sun_visibility) {
    if (!RAYS) return light_along_ray(s, sun_visibility);
    vec3 sum = vec3(0.0);
    for (float i = 0.0; i < F.rays.w; ++i) {
        ray_number = F.quality.w * F.rays.w + i;
        sum += light_along_ray(s, sun_visibility);
    }
    return sum / F.rays.w;
}

// `cover` is how much of the pixel the colour stands for, 1 for anything solid.
vec3 apply_fog(vec3 color, vec3 world, float cover) {
    if (!HAZE) return color;
    vec3 from = view_begins(world), way = world - from;
    float metres = max(length(way), 1e-4);
    Air air = air_between(from, way / metres, metres);
    return color * air.clear + air.glow * cover;
}
