// How far something has moved in the picture since the last frame (src/rhi_vulkan_motion.cpp).

// `before` and `now` in clip space, `most` in pixels, `share` of the way that counts.
vec2 way_between(vec4 before, vec4 now, vec2 size, float share, float most) {
    if (before.w <= 0.0 || now.w <= 0.0) return vec2(0.0);      // beside or behind the camera
    vec2 way = (now.xy / now.w - before.xy / before.w) * 0.5 * size * share;
    float pixels = length(way);
    return pixels > most ? way * (most / pixels) : way;
}
