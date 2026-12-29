// What a ray has hit, as the Surface that include/lighting.glsl lights: the
// counterpart of shaders/mesh.vert and mesh.frag for places the camera may not
// even see. Normal, roughness and occlusion maps are left out; their averages are
// in the material.

// A direction across the mesh's surface or along its normal, out in the world:
// the rows of the inverse matrix are also the columns of the normal matrix.
vec3 ray_normal_to_world(RayInstance i, vec3 n) {
    return normalize(i.to_mesh[0].xyz * n.x + i.to_mesh[1].xyz * n.y + i.to_mesh[2].xyz * n.z);
}
vec3 ray_edge_to_world(RayInstance i, vec3 e) {
    vec3 sum = vec3(0.0);
    for (int k = 0; k < 3; ++k) sum += i.to_mesh[k].xyz * (e[k] / dot(i.to_mesh[k].xyz, i.to_mesh[k].xyz));
    return sum;
}

// The same place tri_places() in surface_maps.glsl picks, for the axis that
// counts most.
vec2 ray_projected(vec3 world, vec3 N, RayMaterial m) {
    vec3 share = abs(N), side = mix(vec3(-1.0), vec3(1.0), greaterThanEqual(N, vec3(0.0)));
    vec2 at = share.y >= max(share.x, share.z) ? world.xz * vec2(side.y, 1.0)
            : share.x >= share.z ? world.zy * vec2(-side.x, -1.0) : world.xy * vec2(side.z, -1.0);
    return at * m.projection.y + m.uv.zw;
}

vec3 ray_picture(float layer, vec2 uv, float repeats) {
    if (layer < 0.0) return vec3(1.0);
    float texels = repeats * float(textureSize(uRayPictures, 0).x);
    return textureLod(uRayPictures, vec3(uv, layer), log2(max(texels, 1.0))).rgb;
}

// `width` is how wide the bundle of light is that this ray stands for, in metres
// where it hits. `glow` leaves the surface by itself, `lit` is the share of light
// that still counts (an instance's emissive tint replaces it).
Surface ray_surface(RayHit hit, vec3 from, vec3 dir, float width, out vec3 glow, out float lit) {
    RayInstance i = gRayInstances.items[hit.instance];
    RayTriangle t = gRayTriangles.items[hit.triangle];
    RayMaterial m = gRayMaterials.items[i.material];
    uvec3 v = uvec3(ray_vertex(hit, 0u), ray_vertex(hit, 1u), ray_vertex(hit, 2u));

    Surface s;
    s.living = LIFELESS;
    s.world = from + dir * hit.dist;
    vec3 edge_b = t.b - t.a, edge_c = t.c - t.a;
    vec3 flat_normal = ray_normal_to_world(i, cross(edge_b, edge_c));
    s.normal = flat_normal;
    if ((i.flags & RAY_POSED) == 0u) {      // the buffer holds a figure's normals before it moved
        vec3 a = ray_vec3(v.x + VERTEX_NORMAL), b = ray_vec3(v.y + VERTEX_NORMAL), c = ray_vec3(v.z + VERTEX_NORMAL);
        vec3 smooth_normal = a + (b - a) * hit.at.x + (c - a) * hit.at.y;
        if (dot(smooth_normal, smooth_normal) > 1e-6) s.normal = ray_normal_to_world(i, smooth_normal);
    }
    if (dot(s.normal, dir) >= 0.0) s.normal = flat_normal;

    vec2 uv_a = ray_vec2(v.x + VERTEX_UV), uv_b = ray_vec2(v.y + VERTEX_UV), uv_c = ray_vec2(v.z + VERTEX_UV);
    vec2 uv = ray_picture_place(hit, ray_mix(hit, uv_a, uv_b, uv_c));
    float repeats = m.projection.y;
    if (m.projection.x > 0.5) {
        uv = ray_projected(s.world, s.normal, m);
    } else {
        vec2 ab = uv_b - uv_a, ac = uv_c - uv_a, tiling = i.uv.x != 0.0 || i.uv.y != 0.0 ? i.uv.xy : m.uv.xy;
        float area = length(cross(ray_edge_to_world(i, edge_b), ray_edge_to_world(i, edge_c)));
        repeats = sqrt(abs((ab.x * ac.y - ab.y * ac.x) * tiling.x * tiling.y) / max(area, 1e-12));
    }

    s.albedo = m.base.rgb * i.color * ray_picture(m.surface.z, uv, repeats * width);
    if ((i.flags & RAY_CHECKER) != 0u) {
        vec2 c = floor(s.world.xz * 0.25);
        s.albedo *= mix(0.68, 1.0, mod(c.x + c.y, 2.0));
    }
    s.metallic = clamp(m.surface.x, 0.0, 1.0);
    s.roughness = clamp(m.surface.y * clamp(i.roughness, 0.02, 4.0), 0.045, 1.0);
    s.occlusion = 1.0;
    s.transparency = 0.0;
    s.translucency = 0.0;
    s.light_map = NO_LIGHT_MAP;
    if (BAKED_LIGHT && i.light_map != 0u) {
        vec2 place = ray_mix(hit, ray_vec2(v.x + VERTEX_LIGHT_MAP_UV), ray_vec2(v.y + VERTEX_LIGHT_MAP_UV),
                             ray_vec2(v.z + VERTEX_LIGHT_MAP_UV));
        LightRect at = gLightRects.rect[i.light_map - 1u];
        s.light_map = vec3(place * at.scale + at.offset, at.page.x);
    }

    glow = vec3(0.0);
    if (any(greaterThan(m.emissive.rgb, vec3(0.0)))) glow = m.emissive.rgb * ray_picture(m.emissive.w, uv, repeats * width);
    glow *= 1.0 + clamp(i.emissive, -1.0, 0.0);      // dai_scene_set_power
    float tint = clamp(i.emissive, 0.0, 1.0);
    lit = 1.0 - tint;
    glow = mix(glow, s.albedo, tint);
    return s;
}
