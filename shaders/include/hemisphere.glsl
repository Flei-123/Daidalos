// Light from all around where nothing better is known: the sky from above, the ground
// from below. Needs include/frame.glsl first.

vec3 hemisphere_light(vec3 dir) {
    return mix(F.ground_color.rgb, F.sky_color.rgb, clamp(dir.y * 0.5 + 0.5, 0.0, 1.0)) * F.sky_color.w;
}
