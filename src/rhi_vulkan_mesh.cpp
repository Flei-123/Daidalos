// Mesh storage: one big vertex and index buffer filled by a bump allocator.

#include "dai_baked_light.h"
#include "rhi_vulkan.hpp"
#include "dai_meshgen.hpp"

#include <cstdio>

namespace {

bool grow_geometry(dai_renderer *r, uint32_t need_verts, uint32_t need_idx) {
    VkDeviceSize vsize = (VkDeviceSize)(r->vtx_used + need_verts) * sizeof(dai_vertex);
    VkDeviceSize isize = (VkDeviceSize)(r->idx_used + need_idx) * sizeof(uint32_t);
    if (r->vbo.size >= vsize && r->ibo.size >= isize) return true;

    VkDeviceSize nv = r->vbo.size ? r->vbo.size : 1 << 16;
    while (nv < vsize) nv *= 2;
    VkDeviceSize ni = r->ibo.size ? r->ibo.size : 1 << 16;
    while (ni < isize) ni *= 2;

    GpuBuffer nvbo{}, nibo{};
    VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (!vk_make_buffer(r, nv, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, host, &nvbo, true)) return false;
    if (!vk_make_buffer(r, ni, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, host, &nibo, true)) return false;
    if (r->vbo.mapped) std::memcpy(nvbo.mapped, r->vbo.mapped, (size_t)r->vtx_used * sizeof(dai_vertex));
    if (r->ibo.mapped) std::memcpy(nibo.mapped, r->ibo.mapped, (size_t)r->idx_used * sizeof(uint32_t));
    vkDeviceWaitIdle(r->dev);
    vk_free_buffer(r, &r->vbo); vk_free_buffer(r, &r->ibo);
    r->vbo = nvbo; r->ibo = nibo;
    return true;
}

} // namespace

extern "C" {

dai_mesh dai_render_mesh_create(dai_renderer *r, const dai_vertex *verts, uint32_t vcount,
                                const uint32_t *indices, uint32_t icount) {
    if (!r || !verts || !vcount) return DAI_MESH_BOX;
    std::vector<uint32_t> gen;
    if (!indices || !icount) {
        gen.resize(vcount);
        for (uint32_t i = 0; i < vcount; ++i) gen[i] = i;
        indices = gen.data(); icount = vcount;
    }
    // Reuse a freed range that is big enough, smallest first. Reloading the
    // same model in an editor asks for exactly the same sizes every time, so
    // this is the difference between a session that grows without bound and
    // one that does not.
    uint32_t best = UINT32_MAX;
    size_t   best_at = 0;
    for (size_t i = 0; i < r->free_meshes.size(); ++i) {
        const MeshEntry &c = r->meshes[r->free_meshes[i]];
        if (c.index_cap < icount || c.vertex_cap < vcount) continue;
        uint32_t waste = (c.index_cap - icount) + (c.vertex_cap - vcount);
        if (best == UINT32_MAX || waste < best) { best = waste; best_at = i; }
    }
    if (best != UINT32_MAX) {
        uint32_t slot = r->free_meshes[best_at];
        r->free_meshes.erase(r->free_meshes.begin() + best_at);
        MeshEntry &e = r->meshes[slot];
        std::memcpy((dai_vertex *)r->vbo.mapped + e.vertex_offset, verts, (size_t)vcount * sizeof(dai_vertex));
        std::memcpy((uint32_t *)r->ibo.mapped + e.first_index, indices, (size_t)icount * sizeof(uint32_t));
        e.index_count = icount;
        e.vertex_count = vcount;
        e.alive = true;
        e.lod_count = 0;
        vk_mesh_bounds(&e, verts, vcount);
        return (dai_mesh)slot;
    }

    if (!grow_geometry(r, vcount, icount)) {
        std::snprintf(r->err, sizeof(r->err), "out of geometry memory");
        return DAI_MESH_BOX;
    }
    std::memcpy((dai_vertex *)r->vbo.mapped + r->vtx_used, verts, (size_t)vcount * sizeof(dai_vertex));
    std::memcpy((uint32_t *)r->ibo.mapped + r->idx_used, indices, (size_t)icount * sizeof(uint32_t));

    MeshEntry e;
    e.first_index = r->idx_used;
    e.index_count = icount;
    e.vertex_offset = (int32_t)r->vtx_used;
    e.vertex_count = vcount;
    e.index_cap = icount;
    e.vertex_cap = vcount;
    e.alive = true;
    vk_mesh_bounds(&e, verts, vcount);
    r->vtx_used += vcount;
    r->idx_used += icount;
    r->meshes.push_back(e);
    return (dai_mesh)(r->meshes.size() - 1);
}

dai_mesh dai_render_mesh_load_obj(dai_renderer *r, const char *path) {
    if (!r || !path) return DAI_MESH_BOX;
    daimesh::Mesh m;
    if (!daimesh::load_obj(path, &m)) {
        std::snprintf(r->err, sizeof(r->err), "could not read OBJ: %s", path);
        return DAI_MESH_BOX;
    }
    return dai_render_mesh_create(r, m.verts.data(), (uint32_t)m.verts.size(),
                                  m.idx.data(), (uint32_t)m.idx.size());
}

void dai_render_mesh_destroy(dai_renderer *r, dai_mesh m) {
    // The builtins are shared by everything; freeing one would make every
    // instance that never asked for a mesh draw garbage.
    if (!r || m < DAI_MESH_BUILTIN_COUNT || m >= r->meshes.size()) return;
    MeshEntry &e = r->meshes[m];
    if (!e.alive) return;                       // double free is a no-op
    e.alive = false;
    e.index_count = 0;                          // draws nothing until reused
    r->free_meshes.push_back(m);
    for (uint32_t i = 0; i < e.lod_count; ++i) dai_render_mesh_destroy(r, e.lod_mesh[i]);
    e.lod_count = 0;
}

int dai_render_mesh_read(dai_renderer *r, dai_mesh m, uint32_t level, dai_vertex *vertices,
                         uint32_t *vertex_count, uint32_t *indices, uint32_t *index_count, float *screen_size) {
    if (!r || m >= r->meshes.size() || !r->meshes[m].alive || level > r->meshes[m].lod_count) return 0;
    const MeshEntry &e = r->meshes[level ? r->meshes[m].lod_mesh[level - 1] : m];
    if (vertex_count) *vertex_count = e.vertex_count;
    if (index_count) *index_count = e.index_count;
    if (screen_size) *screen_size = level ? r->meshes[m].lod_screen[level - 1] : 0.0f;
    if (vertices)
        std::memcpy(vertices, (dai_vertex *)r->vbo.mapped + e.vertex_offset, (size_t)e.vertex_count * sizeof(dai_vertex));
    if (indices)
        std::memcpy(indices, (uint32_t *)r->ibo.mapped + e.first_index, (size_t)e.index_count * sizeof(uint32_t));
    return 1;
}

uint32_t dai_render_mesh_count(dai_renderer *r) { return r ? (uint32_t)r->meshes.size() : 0; }
uint32_t dai_render_mesh_live(dai_renderer *r) {
    if (!r) return 0;
    uint32_t n = 0;
    for (const MeshEntry &e : r->meshes) if (e.alive) ++n;
    return n;
}
uint32_t dai_render_mesh_tris(dai_renderer *r, dai_mesh m) {
    if (!r || m >= r->meshes.size()) return 0;
    return r->meshes[m].index_count / 3;
}

} // extern "C"
