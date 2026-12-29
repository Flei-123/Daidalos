// What a pixel of the sea shows of its waves. Needs include/water.glsl and
// water_ground.glsl first.

#include "sea_shape.glsl"
layout(set = 1, binding = 7) uniform sampler2DArray uSeaSlopes;     // climb along x and z, its square, squeezing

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
