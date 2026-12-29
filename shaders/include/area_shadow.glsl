// The soft shadow of an area lamp out of one shadow map, taken from its middle:
// what stands in between is measured first, then the edge is blurred by how much
// of the lamp the point can look past it (R. Fernando, "Percentage-Closer Soft
// Shadows"). Needs the shadow maps of include/lighting.glsl.

layout(set = 0, binding = 14) uniform sampler2DArray uLampDepth;    // the same maps, to read instead of compare

const int BLOCKER_TAPS = 12, EDGE_TAPS = 20;
const float NEAREST_BLOCKER = 0.25;     // of the way from the lamp: the search would otherwise cover the whole map
const float MAP_NEAR = 0.05;            // kNear in src/rhi_vulkan_lamp_shadow.cpp

vec2 spread(int i, float turn) {        // even over -1..1 squared, moved along by `turn`
    return fract(vec2(turn) + (float(i) + 0.5) * vec2(0.7548776662, 0.5698402910)) * 2.0 - 1.0;
}

// Metres in front of the lamp from the depth in its map, and back.
float metres_in_front(float depth, float range) { return MAP_NEAR * range / (range - depth * (range - MAP_NEAR)); }
float map_depth(float metres, float range) { return range * (metres - MAP_NEAR) / (metres * (range - MAP_NEAR)); }

// How far in front of the lamp the lit surface itself lies elsewhere on the map,
// taken for flat. A wide filter would otherwise find a tilted floor in its own way.
float surface_metres(vec3 normal, float plane, vec2 place, float tangents, float range) {
    float facing = dot(normal, vec3((place.x - 0.5) * tangents, (0.5 - place.y) * tangents, 1.0));
    return facing < -1e-3 ? min(plane / facing, range) : range;
}

float area_shadow_map(Light lg, AreaLamp area, vec3 world, vec3 N, float turn) {
    int map = int(lg.shadow_map) - 1;
    float size = float(textureSize(uLampDepth, 0).x), tangents = F.lamp_texel[map].x * size;
    vec3 way = world - lg.position, normal = vec3(dot(N, area.right), dot(N, area.up), dot(N, lg.direction));
    float plane = dot(N, way), dist = length(way);
    vec3 place;
    if (!on_lamp_map(world, map, place)) return 1.0;
    float deep = metres_in_front(place.z, lg.range);
    float slack = 0.004 * dist + 3.0 * F.lamp_texel[map].x * dist;    // a texel of the map is this uneven
    vec2 lamp = vec2(area.half_width, area.half_height) / tangents;     // as seen on the map from one metre

    float blockers = 0.0, sum = 0.0;
    vec2 search = lamp * (1.0 / NEAREST_BLOCKER - 1.0) / deep;
    for (int i = 0; i < BLOCKER_TAPS; ++i) {        // all of them in every frame: what it misses casts no shadow
        vec2 at = clamp(place.xy + spread(i, turn) * search, 0.0, 0.9999);
        float there = metres_in_front(texelFetch(uLampDepth, ivec3(ivec2(at * size), map), 0).r, lg.range);
        if (there < surface_metres(normal, plane, at, tangents, lg.range) - slack) { sum += there; blockers += 1.0; }
    }
    float blocker = blockers > 0.0 ? sum / blockers : deep;
    vec2 edge = max(lamp * (1.0 / max(blocker, MAP_NEAR) - 1.0 / deep), vec2(1.5 / size));
    float lit = 0.0;
    int taps = samples_here(EDGE_TAPS, 4);
    for (int i = 0; i < taps; ++i) {
        vec2 at = place.xy + spread(i, turn) * edge;
        float surface = surface_metres(normal, plane, at, tangents, lg.range) - slack;
        lit += texture(uLampShadow, vec4(at, float(map), map_depth(max(surface, MAP_NEAR), lg.range)));
    }
    return lit / float(taps);
}
