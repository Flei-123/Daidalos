// Mesh storage: one big vertex and index buffer filled by a bump allocator.

#include "dai_baked_light.h"
#include "rhi_vulkan.hpp"
#include "dai_meshgen.hpp"

#include <algorithm>
#include <cstdio>

namespace {

VkDeviceSize doubled_until(VkDeviceSize size, VkDeviceSize need) {
    if (!size) size = 1 << 16;
    while (size < need) size *= 2;
    return size;
}

// Room for everything in r->vertices and r->indices. Growing hands the contents
// so far to the new buffers.
bool grow_geometry(dai_renderer *r, size_t vertices_so_far, size_t indices_so_far) {
    const VkDeviceSize need_v = r->vertices.size() * sizeof(dai_vertex), need_i = r->indices.size() * sizeof(uint32_t);
    if (r->vbo.size >= need_v && r->ibo.size >= need_i) return true;
    GpuBuffer nvbo{}, nibo{};
    // rays read both as plain arrays
    if (!vk_make_card_buffer(r, doubled_until(r->vbo.size, need_v),
                             VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &nvbo) ||
        !vk_make_card_buffer(r, doubled_until(r->ibo.size, need_i),
                             VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &nibo)) {
        vk_free_buffer(r, &nvbo); vk_free_buffer(r, &nibo);
        return false;
    }
    vk_frames_wait(r);
    vk_free_buffer(r, &r->vbo); vk_free_buffer(r, &r->ibo);
    r->vbo = nvbo; r->ibo = nibo;
    vk_upload(r, r->vbo, 0, r->vertices.data(), vertices_so_far * sizeof(dai_vertex));
    vk_upload(r, r->ibo, 0, r->indices.data(), indices_so_far * sizeof(uint32_t));
    return true;
}

// The only writer of both buffers and of the copies that answer every read.
void write_geometry(dai_renderer *r, MeshEntry &e, const dai_vertex *verts, const uint32_t *indices) {
    e.version = ++r->content_version;
    std::copy_n(verts, e.vertex_count, r->vertices.begin() + e.vertex_offset);
    std::copy_n(indices, e.index_count, r->indices.begin() + e.first_index);
    vk_upload(r, r->vbo, e.vertex_offset * sizeof(dai_vertex), verts, e.vertex_count * sizeof(dai_vertex));
    vk_upload(r, r->ibo, e.first_index * sizeof(uint32_t), indices, e.index_count * sizeof(uint32_t));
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
        e.index_count = icount;
        e.vertex_count = vcount;
        write_geometry(r, e, verts, indices);
        e.alive = true;
        e.shapes = 0;
        e.lod_count = 0;
        vk_mesh_bounds(&e, verts, vcount);
        vk_mesh_solid(&e, verts, indices);
        return (dai_mesh)slot;
    }

    MeshEntry e;
    e.first_index = (uint32_t)r->indices.size();
    e.vertex_offset = (int32_t)r->vertices.size();
    e.index_count = e.index_cap = icount;
    e.vertex_count = e.vertex_cap = vcount;
    r->vertices.resize(r->vertices.size() + vcount);
    r->indices.resize(r->indices.size() + icount);
    if (!grow_geometry(r, e.vertex_offset, e.first_index)) {
        r->vertices.resize(e.vertex_offset);
        r->indices.resize(e.first_index);
        std::snprintf(r->err, sizeof(r->err), "out of geometry memory");
        return DAI_MESH_BOX;
    }
    write_geometry(r, e, verts, indices);
    vk_mesh_bounds(&e, verts, vcount);
    vk_mesh_solid(&e, verts, indices);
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
    if (vertices) std::copy_n(r->vertices.begin() + e.vertex_offset, e.vertex_count, vertices);
    if (vertices && e.shapes)       // what stands there is a place in MorphStore
        for (uint32_t v = 0; v < e.vertex_count; ++v) vertices[v].cap = 0.0f;
    if (indices)
        std::memcpy(indices, r->indices.data() + e.first_index, (size_t)e.index_count * sizeof(uint32_t));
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
