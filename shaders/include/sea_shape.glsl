// The waves of dai_render_sea() as a shape: the sum of a few squares that repeat,
// each turned its own way. src/sea/field.cpp reads the same numbers for the
// simulation. The including shader has W.sea_tile.

const int SEA_TILES = 3;            // DAI_SEA_TILES
layout(set = 1, binding = 6) uniform sampler2DArray uSeaMoved;      // xyz = metres from the place at rest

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
