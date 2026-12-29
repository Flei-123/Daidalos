// How far something has moved in the picture since the last frame (src/rhi_vulkan_motion.cpp).
// Needs include/frame.glsl first.

// Metres that what rests at `at` has come across the picture because the camera has moved
// since `then`, one of the F.seen_*.
vec3 passed_by(vec3 at, mat4 then) {
    vec4 now = F.seen_now * vec4(at, 1.0), before = then * vec4(at, 1.0);
    if (before.w <= 0.0 || now.w <= 0.0) return vec3(0.0);
    vec2 way = (now.xy / now.w - before.xy / before.w) * now.w;
    mat4 axes = transpose(F.seen_now);      // the first two point right and down in the picture
    return axes[0].xyz * (way.x / dot(axes[0].xyz, axes[0].xyz)) + axes[1].xyz * (way.y / dot(axes[1].xyz, axes[1].xyz));
}

// `before` and `now` in clip space, `most` in pixels, `share` of the way that counts.
vec2 way_between(vec4 before, vec4 now, vec2 size, float share, float most) {
    if (before.w <= 0.0 || now.w <= 0.0) return vec2(0.0);      // beside or behind the camera
    vec2 way = (now.xy / now.w - before.xy / before.w) * 0.5 * size * share;
    float pixels = length(way);
    return pixels > most ? way * (most / pixels) : way;
}
