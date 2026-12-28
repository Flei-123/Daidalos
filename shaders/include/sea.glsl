// The waves of dai_render_sea() at a place: the sum of a few squares that repeat, each
// turned its own way. src/sea/field.cpp reads the same numbers for the simulation.
// Needs include/water.glsl and water_ground.glsl first.

const int SEA_TILES = 3;            // DAI_SEA_TILES
layout(set = 1, binding = 6) uniform sampler2DArray uSeaMoved;      // xyz = metres from the place at rest
layout(set = 1, binding = 7) uniform sampler2DArray uSeaSlopes;     // climb along x and z, its square, squeezing

vec3 sea_place(int tile, vec2 rest) {
    vec4 t = W.sea_tile[tile];
    // points are the middles of texels
    vec2 uv = vec2(t.x * rest.x + t.y * rest.y, t.x * rest.y - t.y * rest.x) * t.z + 0.5 / float(textureSize(uSeaMoved, 0).x);
    return vec3(uv, float(tile));
}

// `apart`: metres between the points that ask. Waves shorter than that would only
// make them flicker.
vec3 sea_moved(vec2 rest, float apart) {
    vec3 sum = vec3(0.0);
    for (int i = 0; i < SEA_TILES; ++i)
        sum += textureLod(uSeaMoved, sea_place(i, rest), max(log2(apart * W.sea_tile[i].w), 0.0)).xyz;
    return sum;
}

struct SeaPixel {
    vec2 climb;         // per metre along x and z
    float hidden;       // mean square of the climb of waves smaller than the pixel
    float squeezed;     // 1 = the water folds
};

SeaPixel sea_pixel(vec2 rest) {
    SeaPixel p = SeaPixel(vec2(0.0), 0.0, 0.0);
    for (int i = 0; i < SEA_TILES; ++i) {
        vec4 seen = texture(uSeaSlopes, sea_place(i, rest));
        p.climb += seen.xy;
        p.hidden += max(seen.z - dot(seen.xy, seen.xy), 0.0);
        p.squeezed += seen.w;
    }
    return p;
}

// Waves get lower where the bed comes near: 0 at the shore.
float sea_strength(vec2 rest) {
    if (W.shallow.w < 0.5) return 1.0;
    return clamp((W.surface.x - ground_height(rest)) * W.sea.z, 0.0, 1.0);
}
