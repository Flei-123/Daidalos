// Mesh bounds and level of detail selection.
//
// Both answer the same question - how big is this instance - so they live
// together.

#include "cull/solid_box.hpp"
#include "rhi_vulkan_lod.hpp"
#include "rhi_vulkan_water.hpp"

#include <cstdio>

namespace {

// Skinned meshes are posed by joints the CPU does not track here, so they get
// a generous radius rather than a wrong one.
const float kSkinnedRadiusScale = 4.0f;
// A level gives way to the next from this much above its limit to as much below.
const float FADE = 0.15f;
// The limits are shares of a picture with that many lines. One with fewer shows less detail.
const float FULL_PICTURE_LINES = 1080.0f;

float bias_of(const dai_renderer *r, float lines) {
    const float early = r->quality == DAI_QUALITY_LOW ? 2.0f : 1.0f;    // low quality drops to coarser levels
    return r->lod_bias * r->active.lod_bias * early * fmaxf(FULL_PICTURE_LINES / lines, 1.0f);
}

bool levels_are_valid(const dai_mesh_lod_level *levels, uint32_t count) {
    if (!levels || !count || count > DAI_MAX_LOD_LEVELS) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const dai_mesh_lod_level &l = levels[i];
        if (!l.vertices || !l.vertex_count || !l.indices || !l.index_count) return false;
        if (i > 0 && !(l.screen_size > 0.0f)) return false;
        if (i > 1 && !(l.screen_size < levels[i - 1].screen_size)) return false;
    }
    return true;
}

} // namespace

void vk_mesh_bounds(MeshEntry *e, const dai_vertex *verts, uint32_t count) {
    float ext[3] = { 0, 0, 0 };
    for (uint32_t i = 0; i < count; ++i) {
        const float p[3] = { verts[i].position.x, verts[i].position.y, verts[i].position.z };
        for (int a = 0; a < 3; ++a) ext[a] = fmaxf(ext[a], fabsf(p[a]));
    }
    for (int a = 0; a < 3; ++a) e->extent[a] = ext[a];
    e->solid_box = false;       // decided by vk_mesh_solid(), which needs the indices
}

void vk_mesh_solid(MeshEntry *e, const dai_vertex *verts, const uint32_t *indices) {
    e->solid_box = daicull::is_solid_box(&verts[0].position.x, sizeof(dai_vertex), e->vertex_count, indices,
                                         e->index_count, &e->box_lo, &e->box_hi);
}

static float mesh_radius(const dai_renderer *r, const dai_render_instance &in) {
    const MeshEntry &e = r->meshes[in.mesh < r->meshes.size() ? in.mesh : (uint32_t)DAI_MESH_BOX];
    float x = fabsf(in.scale.x) * e.extent[0];
    float y = fabsf(in.scale.y) * e.extent[1] + fabsf(in.param);
    float z = fabsf(in.scale.z) * e.extent[2];
    return sqrtf(x * x + y * y + z * z);
}

float vk_instance_radius(const dai_renderer *r, const dai_render_instance &in) {
    return mesh_radius(r, in) * (in.joint_count ? kSkinnedRadiusScale : 1.0f);
}

LodRule::LodRule(const dai_renderer *r)
    : bias(bias_of(r, r->side_view ? (float)r->side_lines : FULL_PICTURE_LINES)), eye_{ r->eye[0], r->eye[1], r->eye[2] },
      ortho_(r->ortho_size), tan_half_(tanf(r->fov * 3.14159265f / 360.0f)) {}

LodRule::LodRule(const dai_renderer *r, const Reflection &mirror) : LodRule(r) {
    bias = bias_of(r, FULL_PICTURE_LINES * mirror.lines);
}

LodRule::LodRule(const dai_renderer *r, const LampEye &lamp)
    : bias(bias_of(r, lamp.lines)), eye_{ lamp.at.x, lamp.at.y, lamp.at.z }, ortho_(0.0f), tan_half_(lamp.tan_half) {}

LodRule::LodRule(const dai_renderer *r, float map_half, uint32_t map_lines) : LodRule(r) {
    map_half_ = map_half * FULL_PICTURE_LINES / (float)map_lines;
    texel_half_ = map_half / (float)map_lines;
}

float LodRule::distance(const dai_vec3 &at) const {
    const float dx = at.x - eye_[0], dy = at.y - eye_[1], dz = at.z - eye_[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

float LodRule::bearing(const dai_vec3 &from) const { return atan2f(eye_[0] - from.x, eye_[2] - from.z); }
float LodRule::rise(const dai_vec3 &from) const { return (eye_[1] - from.y) / fmaxf(distance(from), 1e-4f); }

float LodRule::share(float radius, float distance) const {
    return radius / fmaxf(ortho_ > 0.0f ? ortho_ : distance * tan_half_, 1e-4f);
}

float LodRule::detail(float radius, float distance) const {
    const float seen = share(radius, distance);
    return map_half_ > 0.0f ? fminf(seen, radius / map_half_) : seen;
}

float LodRule::past(float limit, float share) const {
    const float t = (limit * (1 + FADE) - share) / fmaxf(limit * 2 * FADE, 1e-9f);
    return fminf(fmaxf(t, 0.0f), 1.0f);
}

LodPick LodRule::pick(const MeshEntry &mesh, float share) const {
    for (uint32_t level = 0; level < mesh.lod_count; ++level) {
        const float gone = past(mesh.lod_screen[level] * bias, share);
        if (gone < 1.0f) return { level, gone };
    }
    return { mesh.lod_count, 0.0f };
}

LodMeshes vk_select_lods(const dai_renderer *r, const LodRule &rule, const dai_render_instance &in) {
    const uint32_t mesh = in.mesh < r->meshes.size() ? in.mesh : (uint32_t)DAI_MESH_BOX;
    const MeshEntry &e = r->meshes[mesh];
    if (!e.lod_count) return { { mesh, 0 }, {}, 1 };
    // the rest pose, not the culling radius: that one would keep a skinned
    // mesh at full detail four times too far
    const LodPick pick = rule.pick(e, rule.detail(mesh_radius(r, in), rule.distance(in.position)));
    const uint32_t finer = pick.level ? e.lod_mesh[pick.level - 1] : mesh;
    const PatternShare all, fine = all.above(pick.coarser), coarse = all.below(pick.coarser);
    if (coarse.nothing()) return { { finer, 0 }, {}, 1 };
    if (fine.nothing()) return { { e.lod_mesh[pick.level], 0 }, {}, 1 };
    return { { finer, e.lod_mesh[pick.level] }, { fine, coarse }, 2 };
}

uint32_t vk_select_lod(const dai_renderer *r, const dai_render_instance &in) {
    const LodMeshes lods = vk_select_lods(r, LodRule(r), in);
    return lods.mesh[lods.count == 2 && lods.share[1].to > 0.5f ? 1 : 0];
}

extern "C" {

dai_mesh dai_render_mesh_create_lods(dai_renderer *r, const dai_mesh_lod_level *levels, uint32_t count) {
    if (!r) return DAI_MESH_BOX;
    if (!levels_are_valid(levels, count)) {
        std::snprintf(r->err, sizeof(r->err), "invalid LOD levels");
        return DAI_MESH_BOX;
    }
    uint32_t made[DAI_MAX_LOD_LEVELS] = {};
    for (uint32_t i = 0; i < count; ++i) {
        const dai_mesh_lod_level &l = levels[i];
        made[i] = dai_render_mesh_create(r, l.vertices, l.vertex_count, l.indices, l.index_count);
        if (made[i] != DAI_MESH_BOX) continue;
        for (uint32_t k = 0; k < i; ++k) dai_render_mesh_destroy(r, made[k]);
        return DAI_MESH_BOX;
    }
    MeshEntry &base = r->meshes[made[0]];
    base.lod_count = count - 1;
    for (uint32_t i = 1; i < count; ++i) {
        base.lod_mesh[i - 1] = made[i];
        base.lod_screen[i - 1] = levels[i].screen_size;
    }
    return made[0];
}

void dai_render_lod_bias(dai_renderer *r, float bias) {
    if (r && bias > 0.0f) r->lod_bias = bias;
}

void dai_render_quality(dai_renderer *r, int quality) {
    if (r && quality >= DAI_QUALITY_LOW && quality <= DAI_QUALITY_ULTRA) r->quality = quality;
}

uint32_t dai_render_last_triangles(dai_renderer *r) { return r ? r->last_triangles : 0; }
uint32_t dai_render_last_shadow_triangles(dai_renderer *r) { return r ? r->last_shadow_triangles : 0; }
uint32_t dai_render_last_mirror_triangles(dai_renderer *r) { return r ? r->last_mirror_triangles : 0; }

} // extern "C"
