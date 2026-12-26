// The shadows of the sun and the lamps out of their depth maps. Needs
// include/frame.glsl and include/smoke_shadow.glsl first.

layout(set = 0, binding = 1) uniform sampler2DArrayShadow uShadow;
layout(set = 0, binding = 4) uniform sampler2DArrayShadow uLampShadow;
layout(constant_id = 0) const bool SPOT_SHADOWS = false;    // set per pipeline, see ScenePassBits

// A tent filter over 3x3 (radius 1) or 5x5 texels in 4 or 9 fetches: the
// hardware already compares and blends 2x2 texels per fetch, so placing and
// weighting the fetches between texels covers the same area without reading it
// again (I. Castano, "Shadow Mapping Summary", as used in The Witness).
float filtered_shadow(sampler2DArrayShadow map, vec2 uv, float texel, float layer, float ref, int radius) {
    if (radius < 1) return texture(map, vec4(uv, layer, ref));
    vec2 st = uv / texel;
    vec2 base = floor(st + 0.5);
    vec2 f = st + 0.5 - base;
    base = (base - 0.5) * texel;

    vec2 weight[3], offset[3];
    int taps = 2;
    float total = 16.0;
    if (radius > 1) {
        weight[0] = 4.0 - 3.0 * f; weight[1] = vec2(7.0); weight[2] = 1.0 + 3.0 * f;
        offset[0] = (3.0 - 2.0 * f) / weight[0] - 2.0;
        offset[1] = (3.0 + f) / weight[1];
        offset[2] = f / weight[2] + 2.0;
        taps = 3;
        total = 144.0;
    } else {
        weight[0] = 3.0 - 2.0 * f; weight[1] = 1.0 + 2.0 * f;
        offset[0] = (2.0 - f) / weight[0] - 1.0;
        offset[1] = f / weight[1] + 1.0;
    }
    float s = 0.0;
    for (int y = 0; y < taps; ++y)
        for (int x = 0; x < taps; ++x)
            s += weight[x].x * weight[y].y *
                 texture(map, vec4(base + vec2(offset[x].x, offset[y].y) * texel, layer, ref));
    return s / total;
}

// Cascade selection by view depth. The cascade index is chosen from the
// distance to the camera rather than from the depth buffer, so it stays stable
// under a moving camera and costs one compare.
// The shadow term.
//
// Two biases, because there are two different errors to hide. The NORMAL
// OFFSET moves the lookup off the surface, along its normal, by about one
// shadow texel measured in WORLD units - that is what kills acne on a face lit
// at a glancing angle, where one texel of the map covers a long stretch of
// surface. It carries the whole load: with the offset alone and no depth bias
// at all, a floor lit at 9 degrees comes out clean, and without it 100% of
// that floor shadows itself (tests/test_shadow_contact.cpp [4]).
//
// The DEPTH bias only mops up what is left, and it is quoted as a LENGTH -
// a fraction of a texel, scaled by the slope - rather than as a constant in
// depth units. The difference is not cosmetic: the cascades have wildly
// different orthographic depth ranges, so the old constant 0.0012 was 7 cm of
// world in the near cascade and 1.7 METRES in the far one. A bias deeper than
// the caster is thick lifts the shadow off the ground entirely, which is how a
// plank 50 m away lost the first 1.3 m of its own shadow.
//
// Both the world size of a texel and the depth-per-metre are read out of the
// light matrix rather than passed in: for an orthographic projection the
// length of its first row is 2/width, so one texel is 2*texel_uv/length(row0)
// metres, and the length of its third row is 1/(far-near).
float solid_shadow(vec3 world, vec3 N, float ndl) {
    if (F.cam_pos.w < 0.5) return 1.0;
    float view_depth = length(F.cam_pos.xyz - world);
    int c = 0;
    if (view_depth > F.cascade_split.x) c = 1;
    if (view_depth > F.cascade_split.y) c = 2;

    float texel = F.sun_color.w;
    // How far the surface tilts away from the light. Clamped, or a face seen
    // exactly edge on pushes the sample point into the next county.
    float slope = clamp(sqrt(max(0.0, 1.0 - ndl * ndl)) / max(ndl, 0.12), 0.0, 3.0);

    vec3 p = vec3(0.0);
    bool inside = false;
    float world_per_texel = 0.0;    // metres covered by one shadow texel
    float depth_per_metre = 0.0;    // and what a metre along the light is worth in z
    for (int attempt = 0; attempt < 2 && !inside; ++attempt) {
        // Second attempt: the widest cascade, which is the only fallback that
        // can still contain the point.
        if (attempt == 1) c = 2;
        mat4 M = F.lightviewproj[c];
        vec3 row0 = vec3(M[0][0], M[1][0], M[2][0]);
        world_per_texel = 2.0 * texel / max(length(row0), 1e-6);
        // The third row is the depth row: its length is 1/(far-near) of this
        // cascade's orthographic box, which turns metres into depth units.
        depth_per_metre = length(vec3(M[0][2], M[1][2], M[2][2]));
        vec3 offset_world = world + N * world_per_texel * (1.0 + 2.0 * slope);

        vec4 lp = M * vec4(offset_world, 1.0);
        p = lp.xyz / lp.w;
        p.xy = p.xy * 0.5 + 0.5;
        inside = !(p.x < 0.002 || p.x > 0.998 || p.y < 0.002 || p.y > 0.998 || p.z > 1.0 || p.z < 0.0);
    }
    if (!inside) return 1.0;

    // The depth bias is a LENGTH, converted into depth units here - not a
    // constant in depth units. Those are not the same thing: 0.0012 of depth
    // is 7 cm in the near cascade and 1.7 METRES in the far one, and a bias
    // deeper than the caster is thick lifts the shadow clean off the ground.
    // What has to be covered is the depth a surface gains across ONE shadow
    // texel, so the bias is quoted in texels and scaled by the slope, which is
    // exactly what a slope scaled bias is - just done where the cascade's own
    // scale is known.
    float bias = world_per_texel * (0.25 + 1.0 * slope) * depth_per_metre;

    return filtered_shadow(uShadow, p.xy, texel, float(c), p.z - bias, int(F.quality.x));
}

float shadow_factor(vec3 world, vec3 N, float ndl) {
    float lit = solid_shadow(world, N, ndl);
    return SMOKE_SHADOW && lit > 0.0 ? lit * smoke_shadow(world) : lit;
}

// Where a point lies on the map of a lamp. false = nowhere, which is lit.
bool on_lamp_map(vec3 at, int map, out vec3 place) {
    vec4 lp = F.lamp_viewproj[map] * vec4(at, 1.0);
    place = lp.xyz / lp.w;
    place.xy = place.xy * 0.5 + 0.5;
    return lp.w > 0.0 && all(greaterThanEqual(place, vec3(0.0))) && all(lessThanEqual(place, vec3(1.0)));
}

// The shadow of a spot or point lamp. The receiver is moved instead of the depth: a
// length along the normal and towards the light means the same at any distance,
// which a constant in perspective depth does not.
float lamp_shadow_factor(vec3 world, vec3 N, float ndl, vec3 to_light, float dist, int map, int radius) {
    float texel_world = F.lamp_texel[map].x * dist;
    float slope = clamp(sqrt(max(0.0, 1.0 - ndl * ndl)) / max(ndl, 0.12), 0.0, 3.0);
    vec3 at = world + N * texel_world * (1.0 + slope) + to_light * texel_world;
    vec3 p;
    if (!on_lamp_map(at, map, p)) return 1.0;
    float texel = 1.0 / float(textureSize(uLampShadow, 0).x);
    return filtered_shadow(uLampShadow, p.xy, texel, float(map), p.z, radius);
}
