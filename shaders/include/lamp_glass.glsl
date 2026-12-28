// The glass in front of a torch: hot middle, the rings of the reflector, a
// darker waist and faint facets. A lamp says how much of it shows as a negative
// `baked` (rhi_vulkan_state.cpp): such a lamp is never in the light map.
float lamp_glass(Light lg, vec3 to_light) {
    if (lg.baked >= 0.0) return 1.0;
    vec3 away = -to_light, axis = lg.direction;
    // any frame across the beam will do: the pattern is nearly round
    vec3 side = normalize(cross(axis, abs(axis.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0)));
    vec2 across = vec2(dot(away, side), dot(away, cross(axis, side)));
    float widest = acos(clamp(lg.cos_outer, -1.0, 1.0));
    float r = acos(clamp(dot(away, axis), -1.0, 1.0)) / max(widest, 1e-3);
    float turn = atan(across.y, across.x);
    float hot = 0.55 * exp(-r * r * 14.0);
    float rings = 0.22 * exp(-pow((r - 0.62) * 11.0, 2.0)) + 0.12 * exp(-pow((r - 0.86) * 16.0, 2.0));
    float facets = 0.06 * sin(turn * 9.0) * smoothstep(0.2, 0.7, r);
    float shape = 0.62 + hot + rings - 0.14 * exp(-pow((r - 0.42) * 9.0, 2.0)) + facets;
    return mix(1.0, shape, min(-lg.baked, 1.0));
}
