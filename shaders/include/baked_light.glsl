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

#include "live_probes.glsl"

const vec3 NO_LIGHT_MAP = vec3(0.0, 0.0, -1.0);
bool has_light_map(vec3 place) { return BAKED_LIGHT && place.z > -0.5; }

// The map holds the light on the bare surface and the mean direction it comes
// from. Leaning the normal towards it brightens, away from it darkens; `a` is
// what the bare surface itself would get, so without a normal map nothing
// changes. Bounded: beside a thin or bent face the texel belongs to another
// slope, and light from behind that one would burst into white dots.
vec3 map_light(vec3 place, vec3 N) {
    vec4 from = texture(uLightDirection, place);
    float facing = max(dot(N, from.xyz - 0.5) + 0.5, 0.0);
    return texture(uLightMap, place).rgb * min(facing / max(from.a, 0.05), 2.0);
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
    return max(vec3(dot(texture(uProbes[0], at), axis), dot(texture(uProbes[1], at), axis),
                    dot(texture(uProbes[2], at), axis)), 0.0);
}
