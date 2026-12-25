// Mesh bounds and level of detail selection.
//
// Both answer the same question - how big is this instance - so they live
// together.

#include "rhi_vulkan.hpp"

#include <cstdio>

namespace {

// Skinned meshes are posed by joints the CPU does not track here, so they get
// a generous radius rather than a wrong one.
const float kSkinnedRadiusScale = 4.0f;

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
    // low quality drops to coarser levels twice as early
    : bias(r->lod_bias * (r->quality == DAI_QUALITY_LOW ? 2.0f : 1.0f)), eye_{ r->eye[0], r->eye[1], r->eye[2] },
      ortho_(r->ortho_size), tan_half_(tanf(r->fov * 3.14159265f / 360.0f)) {}

float LodRule::distance(const dai_vec3 &at) const {
    const float dx = at.x - eye_[0], dy = at.y - eye_[1], dz = at.z - eye_[2];
    return sqrtf(dx * dx + dy * dy + dz * dz);
}

float LodRule::share(float radius, float distance) const {
    return radius / fmaxf(ortho_ > 0.0f ? ortho_ : distance * tan_half_, 1e-4f);
}

uint32_t LodRule::level(const MeshEntry &mesh, float share) const {
    uint32_t level = 0;
    while (level < mesh.lod_count && share < mesh.lod_screen[level] * bias) ++level;
    return level;
}

uint32_t vk_select_lod(const dai_renderer *r, const dai_render_instance &in) {
    const uint32_t mesh = in.mesh < r->meshes.size() ? in.mesh : (uint32_t)DAI_MESH_BOX;
    const MeshEntry &e = r->meshes[mesh];
    if (!e.lod_count) return mesh;
    const LodRule rule(r);
    // the rest pose, not the culling radius: that one would keep a skinned
    // mesh at full detail four times too far
    const uint32_t level = rule.level(e, rule.share(mesh_radius(r, in), rule.distance(in.position)));
    return level ? e.lod_mesh[level - 1] : mesh;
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

} // extern "C"
