// What is left of a surface that has holes, the same for the camera and for the shadow
// maps. Needs the push constants M (include/material.glsl).

layout(constant_id = 15) const bool PATTERN = false;     // set per pipeline, see ScenePassBits
#include "fade.glsl"

// A mask of the samples of `pixel`. `alpha` is that of the base colour map: a cutout is
// there or not, foliage covers its share of the samples.
int samples_left(uint flags, float alpha, vec2 pixel, float picture) {
    int left = PATTERN ? samples_in_share(flags, fade_pattern(pixel, picture)) : -1;
    if (PATTERN && M.detail.w > 0.0) return left & samples_covered(alpha, fade_pattern(pixel.yx + 47.0, picture));
    return alpha < M.base_color.w ? 0 : left;
}
