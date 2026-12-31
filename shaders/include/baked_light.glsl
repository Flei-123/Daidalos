// Light computed beforehand (docs/LIGHTING.md): a light map for what stands
// still, probes in a grid for everything else. Both give irradiance / pi. With
// LIVE_PROBES the grid is the one filled every frame (include/live_probes.glsl).
// Needs include/frame.glsl first.

layout(constant_id = 2) const bool BAKED_LIGHT = false;     // set per pipeline, see ScenePassBits
layout(set = 0, binding = 5) uniform sampler2DArray uLightMap;
layout(set = 0, binding = 6) uniform sampler2DArray uLightDirection;
layout(constant_id = 20) const bool LIVE_PROBES = false;
// per colour: mean of radiance * xyz, mean radiance; [3] = walls of the live grid
layout(set = 0, binding = 7) uniform sampler3D uProbes[4];

#include "light_rects.glsl"
#include "live_probes.glsl"

const vec3 NO_LIGHT_MAP = vec3(0.0, 0.0, -1.0);
bool has_light_map(vec3 place) { return BAKED_LIGHT && place.z > -0.5; }

// The map holds the light on the bare surface and the mean direction it comes
// from. Leaning the normal towards it brightens, away from it darkens; `a` is
// what the bare surface itself would get, so without a normal map nothing
// changes. Bounded: beside a thin or bent face the texel belongs to another
// slope, and light from behind that one would burst into white dots.
float group_factor(int group) { return gLightRects.factors[group >> 2][group & 3]; }

// The lamp groups that reach this piece, each in a layer of its own. They carry
// no direction: a normal map does not show in their light.
vec3 group_light(vec2 uv, int page, int piece) {
    int groups = int(gLightRects.layout_of.x), pages = int(gLightRects.layout_of.y);
    vec3 sum = vec3(0.0);
    for (uint left = floatBitsToUint(gLightRects.rect[piece].page.y); left != 0u; left &= left - 1u) {
        int g = findLSB(int(left));
        float factor = group_factor(g);
        if (factor > 0.0) sum += factor * textureLod(uLightMap, vec3(uv, page + pages * (g + 1)), 0.0).rgb;
    }
    return sum;
}

vec3 map_light(vec3 place, vec3 N) {
    int coded = int(place.z + 0.5), page = coded & 63;
    bool grouped = gLightRects.layout_of.x != 0u;
    if (grouped) place.z = float(page);
    vec4 from = texture(uLightDirection, place);
    float facing = max(dot(N, from.xyz - 0.5) + 0.5, 0.0);
    vec3 plain = texture(uLightMap, place).rgb * min(facing / max(from.a, 0.05), 2.0);
    return grouped ? plain + group_light(place.xy, page, coded >> 6) : plain;
}

// The plain grid and, behind it along z, one for each lamp group.
vec3 grid_light(vec3 at, vec4 axis) {
    int groups = int(gLightRects.layout_of.x);
    float slabs = float(groups + 1), depth = float(textureSize(uProbes[0], 0).z) / slabs;
    // never between two grids: their texels are not neighbours in the room
    float z = clamp(at.z, 0.5 / depth, 1.0 - 0.5 / depth);
    vec3 sum = vec3(0.0);
    for (int slab = 0; slab <= groups; ++slab) {
        float factor = slab == 0 ? 1.0 : group_factor(slab - 1);
        if (factor <= 0.0) continue;
        vec3 place = vec3(at.xy, (z + float(slab)) / slabs);
        sum += factor * vec3(dot(textureLod(uProbes[0], place, 0.0), axis),
                             dot(textureLod(uProbes[1], place, 0.0), axis),
                             dot(textureLod(uProbes[2], place, 0.0), axis));
    }
    return sum;
}

// `inside` fades out over the last step around the grid.
vec3 probe_light(vec3 world, vec3 N, out float inside) {
    if (LIVE_PROBES) return live_probe_light(world, N, inside);
    float spacing = F.probe_scale.w;
    // a little off the surface: the probe behind a wall knows the other room
    vec3 at = (world + N * spacing * 0.3 - F.probe_origin.xyz) * F.probe_scale.xyz;
    vec3 beyond = abs(clamp(at, 0.0, 1.0) - at) / F.probe_scale.xyz;
    inside = clamp(1.0 - max(max(beyond.x, beyond.y), beyond.z) / spacing, 0.0, 1.0) * F.probe_origin.w;
    vec4 axis = vec4(N * 2.0, 1.0);
    return max(grid_light(at, axis), 0.0);
}
