// Probes that are filled while the game runs (shaders/bounce.frag). Unlike baked
// ones they know how far the walls are along the axes, so light does not leak
// through them, and probes inside a wall do not count.
// Needs include/frame.glsl and uProbes[4] first.

#include "probe_grid.glsl"

const float PROBE_SURFACE_OFFSET = 0.25;    // in spacings: a point belongs to the side its face looks to
const float WALL_EDGE = 10.0;               // 1 / spacings over which a probe behind a wall fades out

// `walls` holds per axis the distance ahead and behind in 15ths of a spacing
// (shaders/bounce.frag); `way` leads from the probe to the point, in spacings.
float probe_sees(vec3 walls, vec3 way) {
    ivec3 code = ivec3(walls + 0.5);
    ivec3 reach = ivec3(way.x > 0.0 ? code.x & 15 : code.x >> 4,
                        way.y > 0.0 ? code.y & 15 : code.y >> 4,
                        way.z > 0.0 ? code.z & 15 : code.z >> 4);
    vec3 open = clamp((vec3(reach) / 15.0 - abs(way)) * WALL_EDGE + 1.0, 0.0, 1.0);
    return open.x * open.y * open.z;
}

vec3 live_probe_light(vec3 world, vec3 N, out float inside) {
    float spacing = F.probe_scale.w;
    ivec3 count = ivec3(F.probe_scale.xyz + 0.5);
    vec3 covered = (world - F.probe_origin.xyz) / spacing;
    vec3 margin = min(covered, vec3(count) - covered);
    inside = clamp(min(min(margin.x, margin.y), margin.z), 0.0, 1.0) * F.probe_origin.w;

    vec3 at = (world + N * spacing * PROBE_SURFACE_OFFSET) / spacing - 0.5;
    ivec3 base = ivec3(floor(at));
    vec3 part = at - vec3(base), sum = vec3(0.0);
    vec4 axis = vec4(N * 2.0, 1.0);
    float total = 0.0;
    for (int i = 0; i < 8; ++i) {
        ivec3 corner = ivec3(i & 1, i >> 1 & 1, i >> 2);
        ivec3 cell = base + corner, slot = probe_slot(cell, count);
        vec4 walls = texelFetch(uProbes[3], slot, 0);
        int state = int(walls.w + 0.5);
        if ((state & 1) != 0 || state >> 1 != probe_tag(cell, count)) continue;
        vec3 share = mix(1.0 - part, part, vec3(corner));
        float weight = share.x * share.y * share.z * probe_sees(walls.xyz, at - vec3(cell));
        if (weight <= 0.0) continue;
        sum += weight * vec3(dot(texelFetch(uProbes[0], slot, 0), axis), dot(texelFetch(uProbes[1], slot, 0), axis),
                             dot(texelFetch(uProbes[2], slot, 0), axis));
        total += weight;
    }
    return max(sum / max(total, 1e-4), 0.0);
}
