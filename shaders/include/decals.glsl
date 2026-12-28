// What lies on a surface: blood, rust, signs, footprints (include/dai_decals.h). Each is a box
// that puts its material on what is inside. Laid on before the light, so it costs no draw and
// is lit like all else. Needs lighting.glsl first.

layout(constant_id = 25) const bool DECALS = false;     // set per pipeline, see ScenePassBits

const float DECAL_CELL = 0.5;                           // mirrors src/rhi_vulkan_decal_cells.hpp
const int DECAL_BUCKETS = 4096, DECAL_ENTRIES = 65536;

struct Decal {
    vec4 to_box[3];     // world to -1..1 along each axis
    vec4 color;         // w = opacity
    float roughness, metallic, relief;
    uint group;
    int color_layer, normal_layer, orm_layer;           // -1 = none
    uint pad;
};

layout(std430, set = 0, binding = 16) readonly buffer Decals {
    uint buckets[DECAL_BUCKETS];                        // first entry << 8 | how many
    uint entries[DECAL_ENTRIES];
    Decal all[];
} gDecals;
layout(set = 0, binding = 17) uniform texture2DArray uDecalColor;
layout(set = 0, binding = 18) uniform texture2DArray uDecalNormal;
layout(set = 0, binding = 19) uniform texture2DArray uDecalOrm;
layout(set = 0, binding = 20) uniform sampler uDecalSampler;

const float STEEPEST = 0.25, FULLY = 0.55;      // cosine between the decal and the surface under it
const float FADES_FROM = 0.75;                  // of the depth of the box
const float SCARCELY = 1.0 / 255.0;

uint decal_bucket(vec3 world) {
    ivec3 cell = ivec3(floor(world / DECAL_CELL));
    uint h = uint(cell.x) * 73856093u ^ uint(cell.y) * 19349663u ^ uint(cell.z) * 83492791u;
    return gDecals.buckets[(h ^ (h >> 15)) & uint(DECAL_BUCKETS - 1)];
}

void lay_decal(inout Surface s, Decal d, vec3 ground, vec3 dx, vec3 dy) {
    vec3 at = vec3(dot(d.to_box[0], vec4(s.world, 1.0)), dot(d.to_box[1], vec4(s.world, 1.0)), dot(d.to_box[2], vec4(s.world, 1.0)));
    if (any(greaterThan(abs(at), vec3(1.0)))) return;
    float facing = dot(ground, normalize(d.to_box[2].xyz));
    float cover = d.color.a * smoothstep(STEEPEST, FULLY, facing) * (1.0 - smoothstep(FADES_FROM, 1.0, abs(at.z)));
    if (cover < SCARCELY) return;

    // the top row of a picture is v = 0
    vec2 uv = at.xy * vec2(0.5, -0.5) + 0.5;
    vec2 uv_dx = vec2(dot(d.to_box[0].xyz, dx), -dot(d.to_box[1].xyz, dx)) * 0.5;
    vec2 uv_dy = vec2(dot(d.to_box[0].xyz, dy), -dot(d.to_box[1].xyz, dy)) * 0.5;
    vec4 color = vec4(1.0);
    if (d.color_layer >= 0) color = textureGrad(sampler2DArray(uDecalColor, uDecalSampler), vec3(uv, d.color_layer), uv_dx, uv_dy);
    cover *= color.a;
    if (cover < SCARCELY) return;

    vec3 orm = d.orm_layer >= 0 ? textureGrad(sampler2DArray(uDecalOrm, uDecalSampler), vec3(uv, d.orm_layer), uv_dx, uv_dy).rgb : vec3(1.0);
    // Relief of its own instead of what is under it: a film fills the grain of a wall.
    vec3 normal = ground;
    if (d.normal_layer >= 0) {
        vec2 lean = (textureGrad(sampler2DArray(uDecalNormal, uDecalSampler), vec3(uv, d.normal_layer), uv_dx, uv_dy).xy * 2.0 - 1.0) * d.relief;
        normal = normalize(ground + normalize(d.to_box[0].xyz) * lean.x + normalize(d.to_box[1].xyz) * lean.y);
    }
    s.albedo = mix(s.albedo, color.rgb * d.color.rgb, cover);
    s.roughness = mix(s.roughness, clamp(orm.g * d.roughness, 0.045, 1.0), cover);
    s.metallic = mix(s.metallic, clamp(orm.b * d.metallic, 0.0, 1.0), cover);
    s.occlusion *= mix(1.0, orm.r, cover);
    s.normal = normalize(mix(s.normal, normal, cover));
    s.transparency *= 1.0 - cover;
}

// `ground` = the normal of the surface without its maps, `group` = dai_render_instance.decal_group.
void lay_decals(inout Surface s, vec3 ground, uint group) {
    if (!DECALS) return;
    vec3 dx = dFdx(s.world), dy = dFdy(s.world);
    uint bucket = decal_bucket(s.world), first = bucket >> 8, count = bucket & 255u;
    for (uint i = 0u; i < count; ++i) {
        uint which = gDecals.entries[first + i];
        if (gDecals.all[which].group == group) lay_decal(s, gDecals.all[which], ground, dx, dy);
    }
}
