// Pictures of the terrain's layers: projected along the axes the ground faces, and
// read at a size that grows with the distance. So a slope kilometres away still shows
// a pattern, and nowhere so many repeats that they form a grid.

layout(set = 1, binding = 3) uniform sampler2D uMaps[12];     // per layer: colour, normal, occlusion and roughness

const float LEAST_FACE = 0.15;          // what faces an axis less is not projected along it
const float PIXELS_PER_REPEAT = 256.0;  // more pixels per repeat are wanted before the size grows
const float LARGEST = 2.0;              // sizes grow by four, so often at most

struct GroundPoint {
    vec3 at, dx, dy;                    // world position, how it changes from pixel to pixel
    vec3 facing;                        // share of the projection along each axis
    float width;                        // metres
};

struct GroundMaps {
    vec3 color;
    vec3 climb;                         // of the normal map, per metre
    float occlusion, roughness;
};

struct MapSize { float near, far, mixing; };

// `vWorld` gets its slopes outside of any branch, where the hardware can tell them.
GroundPoint ground_point(vec3 at, vec3 N) {
    GroundPoint p;
    p.at = at; p.dx = dFdx(at); p.dy = dFdy(at);
    p.width = max(length(p.dx), length(p.dy));
    vec3 n = abs(N);
    vec3 f = DETAILED ? n * n * n * n : step(max(n.x, max(n.y, n.z)), n);
    f /= f.x + f.y + f.z;
    f *= step(LEAST_FACE, f);
    p.facing = f / (f.x + f.y + f.z);
    return p;
}

MapSize map_size(float width, float tile) {
    if (!DETAILED) return MapSize(1.0, 1.0, 0.0);
    float level = clamp(0.5 * log2(max(width * PIXELS_PER_REPEAT / tile, 1.0)), 0.0, LARGEST);
    float whole = min(floor(level), LARGEST - 1.0), near = exp2(-2.0 * whole);
    return MapSize(near, near * 0.25, smoothstep(0.2, 0.8, level - whole));
}

vec4 read_sized(sampler2D map, vec2 uv, vec2 dx, vec2 dy, MapSize s) {
    vec4 a = s.mixing < 1.0 ? textureGrad(map, uv * s.near, dx * s.near, dy * s.near) : vec4(0.0);
    if (s.mixing <= 0.0) return a;
    return mix(a, textureGrad(map, uv * s.far + 0.37, dx * s.far, dy * s.far), s.mixing);
}

// One layer. A picture's top row is v = 0: v runs down the walls and towards +z on the floor.
GroundMaps read_layer(int layer, sampler2D color, sampler2D normal, sampler2D orm, GroundPoint p) {
    GroundMaps sum = GroundMaps(vec3(0.0), vec3(0.0), 0.0, 0.0);
    float per_metre = 1.0 / T.tiles[layer];
    MapSize size = map_size(p.width, T.tiles[layer]);
    for (int axis = 0; axis < 3; ++axis) {
        float share = p.facing[axis];
        if (share <= 0.0) continue;
        vec3 u = axis == 0 ? vec3(0, 0, 1) : vec3(1, 0, 0), v = axis == 1 ? vec3(0, 0, 1) : vec3(0, -1, 0);
        vec2 uv = vec2(dot(p.at, u), dot(p.at, v)) * per_metre;
        vec2 dx = vec2(dot(p.dx, u), dot(p.dx, v)) * per_metre, dy = vec2(dot(p.dy, u), dot(p.dy, v)) * per_metre;
        sum.color += share * read_sized(color, uv, dx, dy, size).rgb;
        if (!DETAILED) continue;
        vec2 made = read_sized(orm, uv, dx, dy, size).rg;
        sum.occlusion += share * made.x;
        sum.roughness += share * made.y;
        if (T.bumps[layer] <= 0.0) continue;
        vec2 lean = (read_sized(normal, uv, dx, dy, size).xy * 2.0 - 1.0) * T.bumps[layer];
        // red leans along u, green against v, and what leans that way climbs the other way
        sum.climb += share * (v * lean.y - u * lean.x);
    }
    if (!DETAILED) sum.occlusion = sum.roughness = 1.0;
    sum.color *= T.layer[layer].rgb;
    sum.roughness *= T.layer[layer].w;
    return sum;
}
