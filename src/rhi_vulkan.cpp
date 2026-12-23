// Daidalos - Vulkan 1.3 backend, part 1: device, targets, pipelines, meshes.
//
// Dynamic rendering (core in 1.3): no VkRenderPass, no VkFramebuffer anywhere.
// Renders offscreen into an image that can be read back, so the renderer is
// testable without a display - here through Mesa lavapipe, on a real GPU the
// exact same code path.

#include "rhi_vulkan.hpp"
#include "dai_meshgen.hpp"
#include "dai_shaders_embed.h"

#include <cstdio>
#include <cstdlib>

namespace daiimg {
bool write_png_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);
bool write_ppm_rgb(const char *path, const uint8_t *rgba, uint32_t w, uint32_t h);
}

// ---------------------------------------------------------------- math

Mat4 mat_identity() { Mat4 r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f; return r; }

Mat4 mat_mul(const Mat4 &a, const Mat4 &b) {
    Mat4 r{};
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < 4; ++i) {
            float s = 0;
            for (int k = 0; k < 4; ++k) s += a.m[k * 4 + i] * b.m[c * 4 + k];
            r.m[c * 4 + i] = s;
        }
    return r;
}

static void v_sub(const float a[3], const float b[3], float o[3]) { o[0]=a[0]-b[0]; o[1]=a[1]-b[1]; o[2]=a[2]-b[2]; }
static void v_cross(const float a[3], const float b[3], float o[3]) {
    o[0]=a[1]*b[2]-a[2]*b[1]; o[1]=a[2]*b[0]-a[0]*b[2]; o[2]=a[0]*b[1]-a[1]*b[0];
}
static float v_dot(const float a[3], const float b[3]) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
static void v_norm(float a[3]) { float l = sqrtf(v_dot(a,a)); if (l > 1e-8f) { a[0]/=l; a[1]/=l; a[2]/=l; } }

Mat4 mat_look_at(const float eye[3], const float ctr[3], const float up[3]) {
    float f[3], s[3], u[3];
    v_sub(ctr, eye, f); v_norm(f);
    v_cross(f, up, s);  v_norm(s);
    v_cross(s, f, u);
    Mat4 r = mat_identity();
    r.m[0]=s[0]; r.m[4]=s[1]; r.m[8]=s[2];
    r.m[1]=u[0]; r.m[5]=u[1]; r.m[9]=u[2];
    r.m[2]=-f[0]; r.m[6]=-f[1]; r.m[10]=-f[2];
    r.m[12]=-v_dot(s, eye); r.m[13]=-v_dot(u, eye); r.m[14]=v_dot(f, eye);
    return r;
}

Mat4 mat_perspective(float fov_deg, float aspect, float zn, float zf) {
    float t = tanf(fov_deg * 3.14159265f / 360.0f);
    Mat4 r{};
    r.m[0]  = 1.0f / (aspect * t);
    r.m[5]  = -1.0f / t;                 // y down in Vulkan clip space
    r.m[10] = zf / (zn - zf);
    r.m[11] = -1.0f;
    r.m[14] = (zn * zf) / (zn - zf);
    return r;
}

Mat4 mat_ortho(float l, float rr, float b, float t, float zn, float zf) {
    Mat4 r = mat_identity();
    r.m[0]  = 2.0f / (rr - l);
    r.m[5]  = -2.0f / (t - b);           // same y flip as the perspective matrix
    r.m[10] = 1.0f / (zn - zf);
    r.m[12] = -(rr + l) / (rr - l);
    r.m[13] = (t + b) / (t - b);
    r.m[14] = zn / (zn - zf);
    return r;
}

bool mat_invert(const Mat4 &in, Mat4 *out) {
    const float *m = in.m; float inv[16];
    inv[0]  =  m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4]  = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8]  =  m[4]*m[9]*m[15]  - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]  + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1]  = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5]  =  m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9]  = -m[0]*m[9]*m[15]  + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] =  m[0]*m[9]*m[14]  - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2]  =  m[1]*m[6]*m[15]  - m[1]*m[7]*m[14]  - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7]  - m[13]*m[3]*m[6];
    inv[6]  = -m[0]*m[6]*m[15]  + m[0]*m[7]*m[14]  + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7]  + m[12]*m[3]*m[6];
    inv[10] =  m[0]*m[5]*m[15]  - m[0]*m[7]*m[13]  - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7]  - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]  + m[0]*m[6]*m[13]  + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6]  + m[12]*m[2]*m[5];
    inv[3]  = -m[1]*m[6]*m[11]  + m[1]*m[7]*m[10]  + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7]   + m[9]*m[3]*m[6];
    inv[7]  =  m[0]*m[6]*m[11]  - m[0]*m[7]*m[10]  - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7]   - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]  + m[0]*m[7]*m[9]   + m[4]*m[1]*m[11] - m[4]*m[3]*m[9]  - m[8]*m[1]*m[7]   + m[8]*m[3]*m[5];
    inv[15] =  m[0]*m[5]*m[10]  - m[0]*m[6]*m[9]   - m[4]*m[1]*m[10] + m[4]*m[2]*m[9]  + m[8]*m[1]*m[6]   - m[8]*m[2]*m[5];
    float det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    if (fabsf(det) < 1e-20f) return false;
    det = 1.0f / det;
    for (int i = 0; i < 16; ++i) out->m[i] = inv[i] * det;
    return true;
}

// ---------------------------------------------------------------- helpers

uint32_t vk_find_mem(VkPhysicalDevice p, uint32_t bits, VkMemoryPropertyFlags want) {
    VkPhysicalDeviceMemoryProperties mp;
    vkGetPhysicalDeviceMemoryProperties(p, &mp);
    for (uint32_t i = 0; i < mp.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) return i;
    return UINT32_MAX;
}

bool vk_make_buffer(dai_renderer *r, VkDeviceSize size, VkBufferUsageFlags usage,
                    VkMemoryPropertyFlags props, GpuBuffer *out, bool map) {
    VkBufferCreateInfo bi{ VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bi.size = size; bi.usage = usage; bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(r->dev, &bi, nullptr, &out->buf) != VK_SUCCESS) return false;
    VkMemoryRequirements req; vkGetBufferMemoryRequirements(r->dev, out->buf, &req);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = vk_find_mem(r->phys, req.memoryTypeBits, props);
    if (ai.memoryTypeIndex == UINT32_MAX) return false;
    if (vkAllocateMemory(r->dev, &ai, nullptr, &out->mem) != VK_SUCCESS) return false;
    if (vkBindBufferMemory(r->dev, out->buf, out->mem, 0) != VK_SUCCESS) return false;
    out->size = size;
    if (map && vkMapMemory(r->dev, out->mem, 0, size, 0, &out->mapped) != VK_SUCCESS) return false;
    return true;
}

void vk_free_buffer(dai_renderer *r, GpuBuffer *b) {
    if (!b->buf) return;
    if (b->mapped) { vkUnmapMemory(r->dev, b->mem); b->mapped = nullptr; }
    vkDestroyBuffer(r->dev, b->buf, nullptr);
    vkFreeMemory(r->dev, b->mem, nullptr);
    b->buf = VK_NULL_HANDLE; b->mem = VK_NULL_HANDLE; b->size = 0;
}

void vk_barrier(VkCommandBuffer cb, VkImage img, VkImageAspectFlags aspect,
                VkImageLayout from, VkImageLayout to,
                VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess, uint32_t layers) {
    VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    b.srcStageMask = srcStage; b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage; b.dstAccessMask = dstAccess;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img; b.subresourceRange = { aspect, 0, 1, 0, layers };
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &d);
}

// make_image, spv_dir, load_spv and load_module are deliberately OUTSIDE the
// anonymous namespace below: src/rhi_vulkan_post.cpp creates images and loads
// shader modules exactly the way this file does, and a second copy of either
// is a second place for the memory type search and the embedded-shader
// fallback to drift. Declared in rhi_vulkan.hpp. Everything after them is
// internal to this translation unit.
bool make_image(dai_renderer *r, uint32_t w, uint32_t h, VkFormat fmt, VkSampleCountFlagBits samples,
                VkImageUsageFlags usage, VkImageAspectFlags aspect,
                VkImage *img, VkDeviceMemory *mem, VkImageView *view) {
    VkImageCreateInfo ii{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ii.imageType = VK_IMAGE_TYPE_2D; ii.format = fmt;
    ii.extent = { w, h, 1 };
    ii.mipLevels = 1; ii.arrayLayers = 1; ii.samples = samples;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL; ii.usage = usage;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage(r->dev, &ii, nullptr, img) != VK_SUCCESS) return false;
    VkMemoryRequirements req; vkGetImageMemoryRequirements(r->dev, *img, &req);
    VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = vk_find_mem(r->phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX) return false;
    if (vkAllocateMemory(r->dev, &ai, nullptr, mem) != VK_SUCCESS) return false;
    if (vkBindImageMemory(r->dev, *img, *mem, 0) != VK_SUCCESS) return false;
    VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = *img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
    vi.subresourceRange = { aspect, 0, 1, 0, 1 };
    return vkCreateImageView(r->dev, &vi, nullptr, view) == VK_SUCCESS;
}

const char *spv_dir() {
    const char *e = std::getenv("DAI_SHADER_DIR");
    return e ? e : "shaders";
}

std::vector<uint32_t> load_spv(const char *path, bool *ok) {
    std::vector<uint32_t> out;
    FILE *f = std::fopen(path, "rb");
    if (!f) { *ok = false; return out; }
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
    out.resize((size_t)((n + 3) / 4));
    *ok = (std::fread(out.data(), 1, (size_t)n, f) == (size_t)n);
    std::fclose(f);
    return out;
}

VkShaderModule load_module(dai_renderer *r, const char *name, bool *ok) {
    char p[512];
    std::snprintf(p, sizeof(p), "%s/%s", spv_dir(), name);
    bool got = false;
    std::vector<uint32_t> code = load_spv(p, &got);
    if (!got) {
        // One-file fallback: the shaders are linked into the binary, so the
        // editor runs anywhere with nothing beside it. A file on disk (or
        // DAI_SHADER_DIR) still wins - overrides and hot edits keep working.
        for (int i = 0; i < dai_embedded_shaders_count; ++i) {
            const dai_embedded_shader &e = dai_embedded_shaders[i];
            if (std::strcmp(e.name, name) != 0) continue;
            code.resize(((size_t)e.size + 3) / 4);
            std::memcpy(code.data(), e.data, e.size);
            got = true;
            break;
        }
    }
    if (!got) { *ok = false; return VK_NULL_HANDLE; }
    VkShaderModuleCreateInfo si{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    si.codeSize = code.size() * 4; si.pCode = code.data();
    VkShaderModule m = VK_NULL_HANDLE;
    if (vkCreateShaderModule(r->dev, &si, nullptr, &m) != VK_SUCCESS) *ok = false;
    return m;
}

namespace {

// vertex layout shared by the mesh and shadow pipelines
struct VertexLayout {
    VkVertexInputBindingDescription binds[2];
    VkVertexInputAttributeDescription attrs[14];
    VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    VertexLayout() {
        binds[0] = { 0, sizeof(dai_vertex), VK_VERTEX_INPUT_RATE_VERTEX };
        binds[1] = { 1, sizeof(dai_render_instance), VK_VERTEX_INPUT_RATE_INSTANCE };
        attrs[0] = { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_vertex, position) };
        attrs[1] = { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_vertex, normal) };
        attrs[2] = { 2, 0, VK_FORMAT_R32_SFLOAT,       offsetof(dai_vertex, cap) };
        attrs[3] = { 3, 0, VK_FORMAT_R32G32_SFLOAT,    offsetof(dai_vertex, u) };
        attrs[4] = { 4, 1, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(dai_render_instance, position) };
        attrs[5] = { 5, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(dai_render_instance, rotation) };
        attrs[6] = { 6, 1, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(dai_render_instance, scale) };
        attrs[7] = { 7, 1, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(dai_render_instance, color) };
        attrs[8] = { 8, 1, VK_FORMAT_R32G32B32_SFLOAT,    offsetof(dai_render_instance, param) };
        attrs[9] = { 9, 1, VK_FORMAT_R32_UINT,            offsetof(dai_render_instance, flags) };
        attrs[10] = { 10, 0, VK_FORMAT_R8G8B8A8_UINT,     offsetof(dai_vertex, joints) };
        attrs[11] = { 11, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(dai_vertex, weights) };
        attrs[12] = { 12, 1, VK_FORMAT_R32G32_UINT,       offsetof(dai_render_instance, joint_offset) };
        // uv_scale and uv_offset are adjacent floats, so one vec4 attribute
        // carries both and the instance stream grows by 16 bytes, not 32.
        attrs[13] = { 13, 1, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(dai_render_instance, uv_scale) };
        vi.vertexBindingDescriptionCount = 2; vi.pVertexBindingDescriptions = binds;
        vi.vertexAttributeDescriptionCount = 14; vi.pVertexAttributeDescriptions = attrs;
    }
};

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

// ---------------------------------------------------------------- API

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

dai_renderer *dai_render_create(const dai_render_desc *desc, char *err, size_t err_len) {
    auto fail = [&](const char *m) -> dai_renderer * {
        if (err && err_len) std::snprintf(err, err_len, "%s", m);
        return nullptr;
    };
    dai_renderer *r = new dai_renderer();
    if (desc) {
        if (desc->width)  r->width  = desc->width;
        if (desc->height) r->height = desc->height;
        if (desc->shadow_size > 0) r->shadow_size = (uint32_t)desc->shadow_size;
        if (desc->shadow_size < 0) r->shadows = false;
        if (desc->msaa == 1) r->samples = VK_SAMPLE_COUNT_1_BIT;
        else if (desc->msaa == 2) r->samples = VK_SAMPLE_COUNT_2_BIT;
        else if (desc->msaa == 8) r->samples = VK_SAMPLE_COUNT_8_BIT;
    }

    VkApplicationInfo app{ VK_STRUCTURE_TYPE_APPLICATION_INFO };
    app.pApplicationName = "daidalos";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{ VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ici.pApplicationInfo = &app;

    // Surface extensions are requested whenever the loader has them: headless
    // rendering does not need them, but asking costs nothing and a window
    // cannot be opened later if the instance was built without them.
    uint32_t ext_n = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &ext_n, nullptr);
    std::vector<VkExtensionProperties> exts(ext_n);
    vkEnumerateInstanceExtensionProperties(nullptr, &ext_n, exts.data());
    auto have_ext = [&](const char *name) {
        for (const auto &e : exts) if (!std::strcmp(e.extensionName, name)) return true;
        return false;
    };
    // Ask for every platform surface the loader knows about. Which window
    // backend is actually linked is a build choice; the instance simply has to
    // be capable of whichever one it is.
    std::vector<const char *> want;
    if (have_ext("VK_KHR_surface")) {
        bool any = false;
        want.push_back("VK_KHR_surface");
        if (have_ext("VK_KHR_xlib_surface")) { want.push_back("VK_KHR_xlib_surface"); any = true; }
        if (have_ext("VK_KHR_wayland_surface")) { want.push_back("VK_KHR_wayland_surface"); any = true; }
        if (have_ext("VK_KHR_win32_surface")) { want.push_back("VK_KHR_win32_surface"); any = true; }
        if (any) r->has_surface_ext = true;
        else want.clear();
    }
    ici.enabledExtensionCount = (uint32_t)want.size();
    ici.ppEnabledExtensionNames = want.empty() ? nullptr : want.data();

    const char *layers[] = { "VK_LAYER_KHRONOS_validation" };
    if (desc && desc->validation) { ici.enabledLayerCount = 1; ici.ppEnabledLayerNames = layers; }
    if (vkCreateInstance(&ici, nullptr, &r->instance) != VK_SUCCESS) {
        ici.enabledLayerCount = 0;
        if (vkCreateInstance(&ici, nullptr, &r->instance) != VK_SUCCESS)
            { delete r; return fail("vkCreateInstance failed (no Vulkan 1.3 loader/driver?)"); }
    }

    uint32_t n = 0; vkEnumeratePhysicalDevices(r->instance, &n, nullptr);
    if (n == 0) { dai_render_destroy(r); return fail("no Vulkan device found"); }
    std::vector<VkPhysicalDevice> devs(n);
    vkEnumeratePhysicalDevices(r->instance, &n, devs.data());
    r->phys = devs[0];
    for (VkPhysicalDevice d : devs) {
        VkPhysicalDeviceProperties p; vkGetPhysicalDeviceProperties(d, &p);
        if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) { r->phys = d; break; }
    }
    VkPhysicalDeviceProperties props; vkGetPhysicalDeviceProperties(r->phys, &props);
    std::snprintf(r->device_name, sizeof(r->device_name), "%s (Vulkan %u.%u.%u)",
        props.deviceName, VK_API_VERSION_MAJOR(props.apiVersion),
        VK_API_VERSION_MINOR(props.apiVersion), VK_API_VERSION_PATCH(props.apiVersion));

    // clamp MSAA to what the device can actually do for both attachments
    VkSampleCountFlags sup = props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts;
    while (r->samples != VK_SAMPLE_COUNT_1_BIT && !(sup & r->samples))
        r->samples = (VkSampleCountFlagBits)(r->samples >> 1);

    uint32_t qn = 0; vkGetPhysicalDeviceQueueFamilyProperties(r->phys, &qn, nullptr);
    std::vector<VkQueueFamilyProperties> qs(qn);
    vkGetPhysicalDeviceQueueFamilyProperties(r->phys, &qn, qs.data());
    bool found = false;
    for (uint32_t i = 0; i < qn; ++i)
        if (qs[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { r->qfam = i; found = true; break; }
    if (!found) { dai_render_destroy(r); return fail("no graphics queue family"); }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{ VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    qci.queueFamilyIndex = r->qfam; qci.queueCount = 1; qci.pQueuePriorities = &prio;
    VkPhysicalDeviceVulkan13Features f13{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    f13.dynamicRendering = VK_TRUE; f13.synchronization2 = VK_TRUE;
    VkPhysicalDeviceFeatures2 f2{ VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    f2.pNext = &f13;
    f2.features.depthClamp = VK_TRUE;
    uint32_t dext_n = 0;
    vkEnumerateDeviceExtensionProperties(r->phys, nullptr, &dext_n, nullptr);
    std::vector<VkExtensionProperties> dexts(dext_n);
    vkEnumerateDeviceExtensionProperties(r->phys, nullptr, &dext_n, dexts.data());
    std::vector<const char *> dwant;
    for (const auto &e : dexts)
        if (!std::strcmp(e.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME)) {
            dwant.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
            r->has_swapchain_ext = true;
        }

    VkDeviceCreateInfo dci{ VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    dci.pNext = &f2; dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = (uint32_t)dwant.size();
    dci.ppEnabledExtensionNames = dwant.empty() ? nullptr : dwant.data();
    if (vkCreateDevice(r->phys, &dci, nullptr, &r->dev) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("vkCreateDevice failed (dynamicRendering/sync2 missing?)"); }
    vkGetDeviceQueue(r->dev, r->qfam, 0, &r->queue);

    VkCommandPoolCreateInfo pci{ VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = r->qfam;
    if (vkCreateCommandPool(r->dev, &pci, nullptr, &r->pool) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("vkCreateCommandPool failed"); }
    VkCommandBufferAllocateInfo cbi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    cbi.commandPool = r->pool; cbi.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cbi.commandBufferCount = 1;
    vkAllocateCommandBuffers(r->dev, &cbi, &r->cmd);
    VkFenceCreateInfo fci{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    vkCreateFence(r->dev, &fci, nullptr, &r->fence);

    // ---- targets
    // SAMPLED as well as TRANSFER_SRC: the post chain (rhi_vulkan_post.cpp)
    // binds color_rt as a texture in set_color. Creating it without SAMPLED
    // makes that descriptor invalid - llvmpipe shrugged, Intel returned an
    // undefined (flat grey) image, which is what the first postfx build
    // showed on screen with only the vignette and scanlines visible on top.
    if (!make_image(r, r->width, r->height, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                    VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT, &r->color_rt, &r->color_rt_mem, &r->color_rt_view))
        { dai_render_destroy(r); return fail("colour target could not be created"); }
    if (r->samples != VK_SAMPLE_COUNT_1_BIT &&
        !make_image(r, r->width, r->height, VK_FORMAT_R8G8B8A8_UNORM, r->samples,
                    VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                    &r->color_ms, &r->color_ms_mem, &r->color_ms_view))
        { dai_render_destroy(r); return fail("multisample target could not be created"); }
    if (!make_image(r, r->width, r->height, VK_FORMAT_D32_SFLOAT, r->samples,
                    VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT,
                    &r->depth, &r->depth_mem, &r->depth_view))
        { dai_render_destroy(r); return fail("depth target could not be created"); }

    uint32_t ss = r->shadows ? r->shadow_size : 1;
    if (!r->shadows) r->cascades = 1;
    {
        VkImageCreateInfo ii{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        ii.imageType = VK_IMAGE_TYPE_2D; ii.format = VK_FORMAT_D32_SFLOAT;
        ii.extent = { ss, ss, 1 }; ii.mipLevels = 1; ii.arrayLayers = r->cascades;
        ii.samples = VK_SAMPLE_COUNT_1_BIT; ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        if (vkCreateImage(r->dev, &ii, nullptr, &r->shadow_img) != VK_SUCCESS)
            { dai_render_destroy(r); return fail("shadow array image failed"); }
        VkMemoryRequirements req; vkGetImageMemoryRequirements(r->dev, r->shadow_img, &req);
        VkMemoryAllocateInfo ai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
        ai.allocationSize = req.size;
        ai.memoryTypeIndex = vk_find_mem(r->phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        if (vkAllocateMemory(r->dev, &ai, nullptr, &r->shadow_mem) != VK_SUCCESS)
            { dai_render_destroy(r); return fail("shadow memory failed"); }
        vkBindImageMemory(r->dev, r->shadow_img, r->shadow_mem, 0);

        VkImageViewCreateInfo vi{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        vi.image = r->shadow_img; vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
        vi.format = VK_FORMAT_D32_SFLOAT;
        vi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, r->cascades };
        if (vkCreateImageView(r->dev, &vi, nullptr, &r->shadow_view) != VK_SUCCESS)
            { dai_render_destroy(r); return fail("shadow array view failed"); }
        for (uint32_t i = 0; i < r->cascades; ++i) {
            VkImageViewCreateInfo li{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
            li.image = r->shadow_img; li.viewType = VK_IMAGE_VIEW_TYPE_2D;
            li.format = VK_FORMAT_D32_SFLOAT;
            li.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, i, 1 };
            if (vkCreateImageView(r->dev, &li, nullptr, &r->shadow_layer[i]) != VK_SUCCESS)
                { dai_render_destroy(r); return fail("shadow layer view failed"); }
        }
    }

    VkSamplerCreateInfo sci{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.compareEnable = VK_TRUE; sci.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    sci.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    if (vkCreateSampler(r->dev, &sci, nullptr, &r->shadow_sampler) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("shadow sampler failed"); }

    // ---- buffers
    VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    // Two view slots in one buffer: Scene and Game can share a frame. The
    // descriptor is DYNAMIC, so each view's draws bind their slot by offset -
    // the shader never changes.
    VkPhysicalDeviceProperties pd{};
    vkGetPhysicalDeviceProperties(r->phys, &pd);
    VkDeviceSize ualign = pd.limits.minUniformBufferOffsetAlignment;
    if (ualign < 16) ualign = 16;
    r->ubo_stride = (uint32_t)((sizeof(FrameUBO) + ualign - 1) / ualign * ualign);
    if (!vk_make_buffer(r, (VkDeviceSize)r->ubo_stride * 2, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, host, &r->ubo, true))
        { dai_render_destroy(r); return fail("uniform buffer failed"); }
    if (!vk_make_buffer(r, (VkDeviceSize)r->width * r->height * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                        host, &r->readback, false))
        { dai_render_destroy(r); return fail("readback buffer failed"); }
    r->inst_capacity = 1024;
    if (!vk_make_buffer(r, (VkDeviceSize)r->inst_capacity * sizeof(dai_render_instance),
                        VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, host, &r->inst, true))
        { dai_render_destroy(r); return fail("instance buffer failed"); }

    // ---- descriptors
    VkDescriptorSetLayoutBinding lb[4]{};
    lb[0].binding = 0; lb[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; lb[0].descriptorCount = 1;
    lb[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[1].binding = 1; lb[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; lb[1].descriptorCount = 1;
    lb[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    lb[2].binding = 2; lb[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lb[2].descriptorCount = 1;
    lb[2].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    lb[3].binding = 3; lb[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; lb[3].descriptorCount = 1;
    lb[3].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    dlc.bindingCount = 4; dlc.pBindings = lb;
    if (vkCreateDescriptorSetLayout(r->dev, &dlc, nullptr, &r->dsl) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("descriptor layout failed"); }
    VkDescriptorPoolSize ps[3] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1 },
                                   { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1 },
                                   { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2 } };
    VkDescriptorPoolCreateInfo dpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    dpc.maxSets = 1; dpc.poolSizeCount = 3; dpc.pPoolSizes = ps;
    if (vkCreateDescriptorPool(r->dev, &dpc, nullptr, &r->dpool) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("descriptor pool failed"); }
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    dsa.descriptorPool = r->dpool; dsa.descriptorSetCount = 1; dsa.pSetLayouts = &r->dsl;
    if (vkAllocateDescriptorSets(r->dev, &dsa, &r->dset) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("descriptor set failed"); }

    // joint matrices: one storage buffer for every skinned character in the
    // frame. 1024 joints is ~64 KB and covers a crowd of typical rigs.
    r->joint_capacity = 1024;
    if (!vk_make_buffer(r, (VkDeviceSize)r->joint_capacity * 64, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        host, &r->joints, true))
        { dai_render_destroy(r); return fail("joint buffer failed"); }
    {   // identity so an unskinned draw through a skinned pipeline is harmless
        float *m = (float *)r->joints.mapped;
        for (uint32_t i = 0; i < r->joint_capacity; ++i) {
            std::memset(m + i * 16, 0, 64);
            m[i*16 + 0] = m[i*16 + 5] = m[i*16 + 10] = m[i*16 + 15] = 1.0f;
        }
    }

    r->light_capacity = DAI_MAX_LIGHTS;
    if (!vk_make_buffer(r, (VkDeviceSize)r->light_capacity * sizeof(GpuLight),
                        VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, host, &r->lights, true))
        { dai_render_destroy(r); return fail("light buffer failed"); }
    std::memset(r->lights.mapped, 0, (size_t)r->light_capacity * sizeof(GpuLight));

    VkDescriptorBufferInfo dbi{ r->ubo.buf, 0, sizeof(FrameUBO) };
    VkDescriptorBufferInfo jbi{ r->joints.buf, 0, VK_WHOLE_SIZE };
    VkDescriptorBufferInfo lbi{ r->lights.buf, 0, VK_WHOLE_SIZE };
    VkDescriptorImageInfo dii{ r->shadow_sampler, r->shadow_view, VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet wr[4]{};
    wr[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr[0].dstSet = r->dset; wr[0].dstBinding = 0; wr[0].descriptorCount = 1;
    wr[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC; wr[0].pBufferInfo = &dbi;
    wr[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr[1].dstSet = r->dset; wr[1].dstBinding = 1; wr[1].descriptorCount = 1;
    wr[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; wr[1].pImageInfo = &dii;
    wr[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr[2].dstSet = r->dset; wr[2].dstBinding = 2; wr[2].descriptorCount = 1;
    wr[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[2].pBufferInfo = &jbi;
    wr[3] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    wr[3].dstSet = r->dset; wr[3].dstBinding = 3; wr[3].descriptorCount = 1;
    wr[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER; wr[3].pBufferInfo = &lbi;
    vkUpdateDescriptorSets(r->dev, 4, wr, 0, nullptr);

    // ---- material descriptors: 4 samplers per material, parameters go in
    //      push constants so switching material is one bind and no upload
    VkDescriptorSetLayoutBinding mb[4]{};
    for (int i = 0; i < 4; ++i) {
        mb[i].binding = (uint32_t)i;
        mb[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        mb[i].descriptorCount = 1;
        mb[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    VkDescriptorSetLayoutCreateInfo mlc{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    mlc.bindingCount = 4; mlc.pBindings = mb;
    if (vkCreateDescriptorSetLayout(r->dev, &mlc, nullptr, &r->mat_dsl) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("material descriptor layout failed"); }
    // Materials and the UI's per texture sets share this pool, so it has room
    // for both. A font atlas needs a set and belongs to no material.
    const uint32_t max_sets = DAI_MAX_MATERIALS + DAI_MAX_UI_TEXTURES;
    VkDescriptorPoolSize mps{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * max_sets };
    VkDescriptorPoolCreateInfo mpc{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    mpc.maxSets = max_sets; mpc.poolSizeCount = 1; mpc.pPoolSizes = &mps;
    if (vkCreateDescriptorPool(r->dev, &mpc, nullptr, &r->mat_pool) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("material descriptor pool failed"); }

    VkPhysicalDeviceFeatures feats{};
    vkGetPhysicalDeviceFeatures(r->phys, &feats);
    VkSamplerCreateInfo tsi{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    tsi.magFilter = tsi.minFilter = VK_FILTER_LINEAR;
    tsi.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    tsi.addressModeU = tsi.addressModeV = tsi.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    tsi.maxLod = VK_LOD_CLAMP_NONE;
    tsi.anisotropyEnable = VK_FALSE;      // requested feature is optional, keep it simple
    if (vkCreateSampler(r->dev, &tsi, nullptr, &r->tex_sampler) != VK_SUCCESS)
        { dai_render_destroy(r); return fail("texture sampler failed"); }

    // ---- pipelines
    bool ok = true;
    VkShaderModule vs_mesh = load_module(r, "mesh.vert.spv", &ok);
    VkShaderModule fs_mesh = load_module(r, "mesh.frag.spv", &ok);
    VkShaderModule vs_shadow = load_module(r, "shadow.vert.spv", &ok);
    VkShaderModule vs_sky = load_module(r, "sky.vert.spv", &ok);
    VkShaderModule fs_sky = load_module(r, "sky.frag.spv", &ok);
    VkShaderModule vs_par = load_module(r, "particle.vert.spv", &ok);
    VkShaderModule fs_par = load_module(r, "particle.frag.spv", &ok);
    VkShaderModule vs_ui = load_module(r, "ui.vert.spv", &ok);
    VkShaderModule fs_ui = load_module(r, "ui.frag.spv", &ok);
    VkShaderModule vs_lines = load_module(r, "lines.vert.spv", &ok);
    VkShaderModule fs_lines = load_module(r, "lines.frag.spv", &ok);
    if (!ok) { dai_render_destroy(r); return fail("SPIR-V shaders not found (set DAI_SHADER_DIR)"); }

    VkDescriptorSetLayout sets[2] = { r->dsl, r->mat_dsl };
    VkPushConstantRange pcr{};
    pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
    pcr.size = sizeof(MaterialPush);
    VkPipelineLayoutCreateInfo plci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
    plci.setLayoutCount = 2; plci.pSetLayouts = sets;
    plci.pushConstantRangeCount = 1; plci.pPushConstantRanges = &pcr;
    vkCreatePipelineLayout(r->dev, &plci, nullptr, &r->layout);

    VertexLayout vl;
    VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dys{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    dys.dynamicStateCount = 2; dys.pDynamicStates = dyn;
    VkPipelineViewportStateCreateInfo vps{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    vps.viewportCount = 1; vps.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_BACK_BIT;
    // Meshes are wound counter clockwise seen from OUTSIDE. The y flip in the
    // projection and the right handed view matrix cancel out, so outward faces
    // stay counter clockwise in framebuffer space. Getting this backwards is
    // subtle: you keep seeing the INSIDE of every object, which reads as
    // "everything is lit from the wrong side" rather than as a culling bug.
    // tests/test_render_visual.cpp [4] and [9] pin it down.
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = r->samples;
    VkPipelineMultisampleStateCreateInfo ms1{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms1.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = VK_TRUE; ds.depthWriteEnable = VK_TRUE; ds.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineColorBlendAttachmentState cba{}; cba.colorWriteMask = 0xf;
    VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    cb.attachmentCount = 1; cb.pAttachments = &cba;

    VkFormat colorFmt = VK_FORMAT_R8G8B8A8_UNORM;
    VkPipelineRenderingCreateInfo prc{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
    prc.colorAttachmentCount = 1; prc.pColorAttachmentFormats = &colorFmt;
    prc.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;

    auto stage = [](VkShaderStageFlagBits s, VkShaderModule m) {
        VkPipelineShaderStageCreateInfo i{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
        i.stage = s; i.module = m; i.pName = "main";
        return i;
    };

    VkPipelineShaderStageCreateInfo st_mesh[2] = { stage(VK_SHADER_STAGE_VERTEX_BIT, vs_mesh),
                                                   stage(VK_SHADER_STAGE_FRAGMENT_BIT, fs_mesh) };
    VkGraphicsPipelineCreateInfo gp{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    gp.pNext = &prc; gp.stageCount = 2; gp.pStages = st_mesh;
    gp.pVertexInputState = &vl.vi; gp.pInputAssemblyState = &ia; gp.pViewportState = &vps;
    gp.pRasterizationState = &rs; gp.pMultisampleState = &ms; gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb; gp.pDynamicState = &dys; gp.layout = r->layout;
    VkResult pr = vkCreateGraphicsPipelines(r->dev, VK_NULL_HANDLE, 1, &gp, nullptr, &r->pipe_mesh);

    // sky: no vertex input, no depth write, draws behind everything
    VkPipelineVertexInputStateCreateInfo empty_vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    VkPipelineDepthStencilStateCreateInfo ds_sky{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds_sky.depthTestEnable = VK_FALSE; ds_sky.depthWriteEnable = VK_FALSE;
    VkPipelineRasterizationStateCreateInfo rs_sky = rs; rs_sky.cullMode = VK_CULL_MODE_NONE;
    VkPipelineShaderStageCreateInfo st_sky[2] = { stage(VK_SHADER_STAGE_VERTEX_BIT, vs_sky),
                                                  stage(VK_SHADER_STAGE_FRAGMENT_BIT, fs_sky) };
    VkGraphicsPipelineCreateInfo gs = gp;
    gs.pStages = st_sky; gs.pVertexInputState = &empty_vi;
    gs.pDepthStencilState = &ds_sky; gs.pRasterizationState = &rs_sky;
    VkResult sr = vkCreateGraphicsPipelines(r->dev, VK_NULL_HANDLE, 1, &gs, nullptr, &r->pipe_sky);

    // shadow: depth only, NOTHING culled, depth clamp so casters behind the
    // light plane survive.
    //
    // Culling the FRONT faces here is the classic acne dodge: the map then
    // holds the caster's far side, so a surface can never shadow itself. It
    // also detaches every shadow from its object. The occluder nearest the
    // contact point becomes the caster's BACK face, which meets the receiver at
    // zero depth difference, so ANY bias opens a bright gap between a crate and
    // its own shadow - measured at 66 mm for a crate 7 m away and 1.14 m for
    // one 50 m away (tests/test_shadow_contact.cpp). Keeping the light facing
    // surface instead puts the entire thickness of the caster between occluder
    // and receiver, and the acne that would let back in is what the normal
    // offset in mesh.frag is for - measured: it holds, with a factor of four
    // to spare.
    //
    // NONE rather than BACK so that single sided geometry - a plane, an
    // imported wall, a leaf card - still casts. It costs ~4% of a frame in the
    // visual tests on llvmpipe, and less than that on a GPU.
    VkPipelineRenderingCreateInfo prc_sh{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
    prc_sh.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
    VkPipelineRasterizationStateCreateInfo rs_sh = rs;
    rs_sh.cullMode = VK_CULL_MODE_NONE;
    rs_sh.depthClampEnable = VK_TRUE;
    VkPipelineColorBlendStateCreateInfo cb_sh{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    VkPipelineShaderStageCreateInfo st_sh[1] = { stage(VK_SHADER_STAGE_VERTEX_BIT, vs_shadow) };
    VkGraphicsPipelineCreateInfo gsh = gp;
    gsh.pNext = &prc_sh; gsh.stageCount = 1; gsh.pStages = st_sh;
    gsh.pRasterizationState = &rs_sh; gsh.pMultisampleState = &ms1;
    gsh.pColorBlendState = &cb_sh;
    VkResult hr = vkCreateGraphicsPipelines(r->dev, VK_NULL_HANDLE, 1, &gsh, nullptr, &r->pipe_shadow);

    // particles: instanced billboards, premultiplied alpha, depth tested but
    // not depth writing, no culling (a billboard has no back)
    VkVertexInputBindingDescription pbind{ 0, sizeof(dai_particle), VK_VERTEX_INPUT_RATE_INSTANCE };
    VkVertexInputAttributeDescription pattr[7] = {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_particle, position) },
        { 1, 0, VK_FORMAT_R32_SFLOAT,       offsetof(dai_particle, size) },
        { 2, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(dai_particle, color) },
        { 3, 0, VK_FORMAT_R32_SFLOAT,       offsetof(dai_particle, alpha) },
        { 4, 0, VK_FORMAT_R32_SFLOAT,       offsetof(dai_particle, rotation) },
        { 5, 0, VK_FORMAT_R32_UINT,         offsetof(dai_particle, blend) },
        { 6, 0, VK_FORMAT_R32_UINT,         offsetof(dai_particle, frame) },
    };
    VkPipelineVertexInputStateCreateInfo pvi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    pvi.vertexBindingDescriptionCount = 1; pvi.pVertexBindingDescriptions = &pbind;
    pvi.vertexAttributeDescriptionCount = 7; pvi.pVertexAttributeDescriptions = pattr;

    VkPipelineDepthStencilStateCreateInfo ds_par{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds_par.depthTestEnable = VK_TRUE; ds_par.depthWriteEnable = VK_FALSE;
    ds_par.depthCompareOp = VK_COMPARE_OP_LESS;
    VkPipelineRasterizationStateCreateInfo rs_par = rs; rs_par.cullMode = VK_CULL_MODE_NONE;
    VkPipelineColorBlendAttachmentState cba_par{};
    cba_par.blendEnable = VK_TRUE;
    cba_par.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    cba_par.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cba_par.colorBlendOp = VK_BLEND_OP_ADD;
    cba_par.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    cba_par.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cba_par.alphaBlendOp = VK_BLEND_OP_ADD;
    cba_par.colorWriteMask = 0xf;
    VkPipelineColorBlendStateCreateInfo cb_par{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    cb_par.attachmentCount = 1; cb_par.pAttachments = &cba_par;
    VkPipelineShaderStageCreateInfo st_par[2] = { stage(VK_SHADER_STAGE_VERTEX_BIT, vs_par),
                                                  stage(VK_SHADER_STAGE_FRAGMENT_BIT, fs_par) };
    VkGraphicsPipelineCreateInfo gpar = gp;
    gpar.pStages = st_par; gpar.pVertexInputState = &pvi;
    gpar.pDepthStencilState = &ds_par; gpar.pRasterizationState = &rs_par;
    gpar.pColorBlendState = &cb_par;
    VkResult par = vkCreateGraphicsPipelines(r->dev, VK_NULL_HANDLE, 1, &gpar, nullptr, &r->pipe_particle);

    // UI: screen space triangles, no depth at all, premultiplied alpha
    struct UIVert { float x, y, u, v; uint32_t col; };
    VkVertexInputBindingDescription ubind{ 0, sizeof(UIVert), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription uattr[3] = {
        { 0, 0, VK_FORMAT_R32G32_SFLOAT, 0 },
        { 1, 0, VK_FORMAT_R32G32_SFLOAT, 8 },
        { 2, 0, VK_FORMAT_R8G8B8A8_UNORM, 16 },
    };
    VkPipelineVertexInputStateCreateInfo uvi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    uvi.vertexBindingDescriptionCount = 1; uvi.pVertexBindingDescriptions = &ubind;
    uvi.vertexAttributeDescriptionCount = 3; uvi.pVertexAttributeDescriptions = uattr;
    VkPipelineDepthStencilStateCreateInfo ds_ui{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds_ui.depthTestEnable = VK_FALSE; ds_ui.depthWriteEnable = VK_FALSE;
    VkPipelineRasterizationStateCreateInfo rs_ui = rs; rs_ui.cullMode = VK_CULL_MODE_NONE;
    VkPipelineColorBlendAttachmentState cba_ui{};
    cba_ui.blendEnable = VK_TRUE;
    cba_ui.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    cba_ui.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cba_ui.colorBlendOp = VK_BLEND_OP_ADD;
    cba_ui.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    cba_ui.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    cba_ui.alphaBlendOp = VK_BLEND_OP_ADD;
    cba_ui.colorWriteMask = 0xf;
    VkPipelineColorBlendStateCreateInfo cb_ui{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    cb_ui.attachmentCount = 1; cb_ui.pAttachments = &cba_ui;
    VkPipelineShaderStageCreateInfo st_ui[2] = { stage(VK_SHADER_STAGE_VERTEX_BIT, vs_ui),
                                                 stage(VK_SHADER_STAGE_FRAGMENT_BIT, fs_ui) };
    VkGraphicsPipelineCreateInfo gui = gp;
    gui.pStages = st_ui; gui.pVertexInputState = &uvi;
    gui.pDepthStencilState = &ds_ui; gui.pRasterizationState = &rs_ui;
    gui.pColorBlendState = &cb_ui;
    VkResult uir = vkCreateGraphicsPipelines(r->dev, VK_NULL_HANDLE, 1, &gui, nullptr, &r->pipe_ui);
    if (uir != VK_SUCCESS) pr = uir;

    // World lines: line list, depth tested against the scene, no depth write,
    // premultiplied-alpha blend like the particles. Vertex is a bare vec3.
    VkVertexInputBindingDescription lbind{ 0, 12, VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription lattr{ 0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0 };
    VkPipelineVertexInputStateCreateInfo lvi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    lvi.vertexBindingDescriptionCount = 1; lvi.pVertexBindingDescriptions = &lbind;
    lvi.vertexAttributeDescriptionCount = 1; lvi.pVertexAttributeDescriptions = &lattr;
    VkPipelineInputAssemblyStateCreateInfo ia_line{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia_line.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;
    VkPipelineDepthStencilStateCreateInfo ds_line{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds_line.depthTestEnable = VK_TRUE; ds_line.depthWriteEnable = VK_FALSE;
    ds_line.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineRasterizationStateCreateInfo rs_line = rs_ui;
    VkPipelineShaderStageCreateInfo st_line[2] = { stage(VK_SHADER_STAGE_VERTEX_BIT, vs_lines),
                                                   stage(VK_SHADER_STAGE_FRAGMENT_BIT, fs_lines) };
    VkGraphicsPipelineCreateInfo gli = gui;
    gli.pStages = st_line; gli.pVertexInputState = &lvi; gli.pInputAssemblyState = &ia_line;
    gli.pDepthStencilState = &ds_line; gli.pRasterizationState = &rs_line;
    VkResult lir = vkCreateGraphicsPipelines(r->dev, VK_NULL_HANDLE, 1, &gli, nullptr, &r->pipe_lines);
    if (lir != VK_SUCCESS) pr = lir;

    for (VkShaderModule m : { vs_mesh, fs_mesh, vs_shadow, vs_sky, fs_sky, vs_par, fs_par, vs_ui, fs_ui, vs_lines, fs_lines })
        vkDestroyShaderModule(r->dev, m, nullptr);
    if (pr != VK_SUCCESS || sr != VK_SUCCESS || hr != VK_SUCCESS || par != VK_SUCCESS)
        { dai_render_destroy(r); return fail("vkCreateGraphicsPipelines failed"); }

    // ---- built in meshes, in the order of the DAI_MESH_* enum
    daimesh::Mesh gen[DAI_MESH_BUILTIN_COUNT];
    gen[DAI_MESH_BOX] = daimesh::box();
    gen[DAI_MESH_SPHERE] = daimesh::sphere();
    gen[DAI_MESH_CAPSULE] = daimesh::capsule();
    gen[DAI_MESH_CYLINDER] = daimesh::cylinder();
    gen[DAI_MESH_CONE] = daimesh::cone();
    gen[DAI_MESH_PLANE] = daimesh::plane();
    for (int i = 0; i < DAI_MESH_BUILTIN_COUNT; ++i)
        dai_render_mesh_create(r, gen[i].verts.data(), (uint32_t)gen[i].verts.size(),
                               gen[i].idx.data(), (uint32_t)gen[i].idx.size());

    if (!vk_init_default_material(r)) { dai_render_destroy(r); return fail("default material failed"); }

    // Post processing. A failure here is NOT fatal: the chain is off by
    // default, so a device that could not build it still renders every frame
    // the same way it did before the feature existed. post_ready is what
    // dai_render_postfx checks, and a host that switches the chain on without
    // it simply gets the plain frame.
    r->post_ready = vk_post_init(r) && vk_post_make_targets(r);

    return r;
}

void dai_render_destroy(dai_renderer *r) {
    if (!r) return;
    if (r->dev) {
        vkDeviceWaitIdle(r->dev);
        if (r->pipe_mesh) vkDestroyPipeline(r->dev, r->pipe_mesh, nullptr);
        if (r->pipe_sky) vkDestroyPipeline(r->dev, r->pipe_sky, nullptr);
        if (r->pipe_shadow) vkDestroyPipeline(r->dev, r->pipe_shadow, nullptr);
        if (r->pipe_particle) vkDestroyPipeline(r->dev, r->pipe_particle, nullptr);
        if (r->pipe_ui) vkDestroyPipeline(r->dev, r->pipe_ui, nullptr);
        if (r->pipe_lines) vkDestroyPipeline(r->dev, r->pipe_lines, nullptr);
        vk_free_buffer(r, &r->lines);
        vk_free_buffer(r, &r->ui_verts);
        vk_free_buffer(r, &r->particles);
        if (r->layout) vkDestroyPipelineLayout(r->dev, r->layout, nullptr);
        if (r->dpool) vkDestroyDescriptorPool(r->dev, r->dpool, nullptr);
        if (r->dsl) vkDestroyDescriptorSetLayout(r->dev, r->dsl, nullptr);
        vk_free_buffer(r, &r->vbo); vk_free_buffer(r, &r->ibo);
        vk_free_buffer(r, &r->inst); vk_free_buffer(r, &r->ubo); vk_free_buffer(r, &r->readback);
        vk_free_buffer(r, &r->joints);
        vk_free_buffer(r, &r->lights);
        if (r->shadow_sampler) vkDestroySampler(r->dev, r->shadow_sampler, nullptr);
        if (r->tex_sampler) vkDestroySampler(r->dev, r->tex_sampler, nullptr);
        if (r->mat_pool) vkDestroyDescriptorPool(r->dev, r->mat_pool, nullptr);
        if (r->mat_dsl) vkDestroyDescriptorSetLayout(r->dev, r->mat_dsl, nullptr);
        for (TextureEntry &t : r->textures) {
            if (t.view) vkDestroyImageView(r->dev, t.view, nullptr);
            if (t.image) vkDestroyImage(r->dev, t.image, nullptr);
            if (t.mem) vkFreeMemory(r->dev, t.mem, nullptr);
        }
        // Before the colour targets: the post sets point at color_rt's view.
        vk_post_destroy(r);
        for (auto v : { r->color_ms_view, r->color_rt_view, r->depth_view, r->shadow_view })
            if (v) vkDestroyImageView(r->dev, v, nullptr);
        for (uint32_t i = 0; i < DAI_SHADOW_CASCADES; ++i)
            if (r->shadow_layer[i]) vkDestroyImageView(r->dev, r->shadow_layer[i], nullptr);
        if (r->color_ms) { vkDestroyImage(r->dev, r->color_ms, nullptr); vkFreeMemory(r->dev, r->color_ms_mem, nullptr); }
        if (r->color_rt) { vkDestroyImage(r->dev, r->color_rt, nullptr); vkFreeMemory(r->dev, r->color_rt_mem, nullptr); }
        if (r->depth) { vkDestroyImage(r->dev, r->depth, nullptr); vkFreeMemory(r->dev, r->depth_mem, nullptr); }
        if (r->shadow_img) { vkDestroyImage(r->dev, r->shadow_img, nullptr); vkFreeMemory(r->dev, r->shadow_mem, nullptr); }
        if (r->fence) vkDestroyFence(r->dev, r->fence, nullptr);
        if (r->pool) vkDestroyCommandPool(r->dev, r->pool, nullptr);
        vkDestroyDevice(r->dev, nullptr);
    }
    if (r->instance) vkDestroyInstance(r->instance, nullptr);
    delete r;
}

const char *dai_render_device_name(dai_renderer *r) { return r ? r->device_name : "none"; }
const char *dai_render_last_error(dai_renderer *r) { return r ? r->err : "no renderer"; }
uint32_t dai_render_width(dai_renderer *r) { return r ? r->width : 0; }
uint32_t dai_render_height(dai_renderer *r) { return r ? r->height : 0; }
double dai_render_last_ms(dai_renderer *r) { return r ? r->last_ms : 0.0; }
uint32_t dai_render_last_draws(dai_renderer *r) { return r ? r->last_draws : 0; }

void dai_render_camera(dai_renderer *r, dai_vec3 eye, dai_vec3 target, dai_vec3 up,
                       float fov_deg, float znear, float zfar) {
    if (!r) return;
    r->eye[0]=eye.x; r->eye[1]=eye.y; r->eye[2]=eye.z;
    r->target[0]=target.x; r->target[1]=target.y; r->target[2]=target.z;
    r->up[0]=up.x; r->up[1]=up.y; r->up[2]=up.z;
    r->fov = fov_deg; r->znear = znear; r->zfar = zfar;
}

void dai_render_light(dai_renderer *r, dai_vec3 d) {
    if (!r) return;
    float v[3] = { d.x, d.y, d.z }; v_norm(v);
    r->sun_dir[0]=v[0]; r->sun_dir[1]=v[1]; r->sun_dir[2]=v[2];
}

void dai_render_sun(dai_renderer *r, dai_vec3 dir, dai_vec3 color, float intensity) {
    if (!r) return;
    dai_render_light(r, dir);
    r->sun_color[0]=color.x; r->sun_color[1]=color.y; r->sun_color[2]=color.z;
    r->sun_intensity = intensity;
}

void dai_render_ambient(dai_renderer *r, dai_vec3 sky, dai_vec3 ground, float intensity) {
    if (!r) return;
    r->sky_color[0]=sky.x; r->sky_color[1]=sky.y; r->sky_color[2]=sky.z;
    r->ground_color[0]=ground.x; r->ground_color[1]=ground.y; r->ground_color[2]=ground.z;
    r->ambient = intensity;
}

void dai_render_clear_color(dai_renderer *r, float rr, float gg, float bb) {
    if (!r) return;
    r->clear[0]=rr; r->clear[1]=gg; r->clear[2]=bb;
}

void dai_render_sky(dai_renderer *r, int enabled) { if (r) r->sky_enabled = enabled; }

void dai_render_joints(dai_renderer *r, const float *matrices, uint32_t count) {
    if (!r || !r->joints.mapped) return;
    if (!matrices || !count) { r->joint_count = 0; return; }
    if (count > r->joint_capacity) count = r->joint_capacity;   // clamp, never overrun
    std::memcpy(r->joints.mapped, matrices, (size_t)count * 64);
    r->joint_count = count;
}

uint32_t dai_render_max_joints(dai_renderer *r) { return r ? r->joint_capacity : 0; }

dai_light dai_light_point(dai_vec3 p, dai_vec3 c, float intensity, float range) {
    dai_light l{};
    l.position = p; l.color = c; l.intensity = intensity;
    l.range = range > 0.01f ? range : 1.0f;
    l.direction = { 0, -1, 0 };
    l.inner_deg = 0; l.outer_deg = 180.0f;
    l.type = DAI_LIGHT_POINT;
    return l;
}

dai_light dai_light_spot(dai_vec3 p, dai_vec3 dir, dai_vec3 c, float intensity,
                         float range, float inner, float outer) {
    dai_light l = dai_light_point(p, c, intensity, range);
    l.direction = dir;
    l.inner_deg = inner;
    l.outer_deg = outer > inner ? outer : inner + 1.0f;
    l.type = DAI_LIGHT_SPOT;
    return l;
}

void dai_render_lights(dai_renderer *r, const dai_light *lights, uint32_t count) {
    if (!r || !r->lights.mapped) return;
    if (!lights || !count) { r->light_count = 0; return; }
    if (count > r->light_capacity) count = r->light_capacity;
    GpuLight *dst = (GpuLight *)r->lights.mapped;
    for (uint32_t i = 0; i < count; ++i) {
        const dai_light &l = lights[i];
        GpuLight &g = dst[i];
        g.position[0] = l.position.x; g.position[1] = l.position.y; g.position[2] = l.position.z;
        g.range = l.range > 0.01f ? l.range : 1.0f;
        g.color[0] = l.color.x; g.color[1] = l.color.y; g.color[2] = l.color.z;
        g.intensity = l.intensity;
        float dx = l.direction.x, dy = l.direction.y, dz = l.direction.z;
        float len = sqrtf(dx*dx + dy*dy + dz*dz);
        if (len < 1e-6f) { dx = 0; dy = -1; dz = 0; len = 1.0f; }
        g.direction[0] = dx/len; g.direction[1] = dy/len; g.direction[2] = dz/len;
        g.cos_inner = cosf(l.inner_deg * 3.14159265f / 180.0f);
        g.cos_outer = cosf(l.outer_deg * 3.14159265f / 180.0f);
        g.type = (float)l.type;
        g.pad0 = g.pad1 = 0.0f;
    }
    r->light_count = count;
}

uint32_t dai_render_max_lights(dai_renderer *r) { return r ? r->light_capacity : 0; }
void dai_render_culling(dai_renderer *r, int on) { if (r) r->culling = on ? 1 : 0; }
uint32_t dai_render_last_culled(dai_renderer *r) { return r ? r->last_culled : 0; }
uint32_t dai_render_last_visible(dai_renderer *r) { return r ? r->last_visible : 0; }

void dai_render_ui(dai_renderer *r, const void *vertices, uint32_t vertex_count,
                   const uint32_t *counts, const uint32_t *textures, uint32_t batches) {
    if (!r) return;
    r->ui_batch_counts.clear();
    r->ui_batch_textures.clear();
    r->ui_vertex_count = 0;
    if (!vertices || !vertex_count || !batches) return;

    const uint32_t stride = 20;                 // vec2 pos + vec2 uv + rgba8
    if (vertex_count > r->ui_capacity) {
        uint32_t cap = r->ui_capacity ? r->ui_capacity : 4096;
        while (cap < vertex_count) cap *= 2;
        GpuBuffer nb{};
        if (!vk_make_buffer(r, (VkDeviceSize)cap * stride, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &nb, true)) return;
        vkDeviceWaitIdle(r->dev);
        vk_free_buffer(r, &r->ui_verts);
        r->ui_verts = nb;
        r->ui_capacity = cap;
    }
    std::memcpy(r->ui_verts.mapped, vertices, (size_t)vertex_count * stride);
    r->ui_vertex_count = vertex_count;
    for (uint32_t i = 0; i < batches; ++i) {
        r->ui_batch_counts.push_back(counts[i]);
        r->ui_batch_textures.push_back(textures[i]);
    }
}

void dai_render_lines(dai_renderer *r, const float *xyz, uint32_t count,
                      float red, float green, float blue, float alpha) {
    if (!r) return;
    if (!xyz || !count) { r->lines_count = 0; return; }
    if (count > r->lines_capacity) {
        uint32_t cap = r->lines_capacity ? r->lines_capacity : 512;
        while (cap < count) cap *= 2;
        GpuBuffer nb{};
        if (!vk_make_buffer(r, (VkDeviceSize)cap * 12, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &nb, true)) { r->lines_count = 0; return; }
        vkDeviceWaitIdle(r->dev);
        vk_free_buffer(r, &r->lines);
        r->lines = nb;
        r->lines_capacity = cap;
    }
    std::memcpy(r->lines.mapped, xyz, (size_t)count * 12);
    r->lines_count = count;
    r->lines_color[0] = red * alpha; r->lines_color[1] = green * alpha;
    r->lines_color[2] = blue * alpha; r->lines_color[3] = 1.0f;
}

void dai_render_particles(dai_renderer *r, const dai_particle *particles, uint32_t count) {
    if (!r) return;
    if (!particles || !count) { r->particle_count = 0; return; }
    if (count > r->particle_capacity) {
        uint32_t cap = r->particle_capacity ? r->particle_capacity : 1024;
        while (cap < count) cap *= 2;
        GpuBuffer nb{};
        if (!vk_make_buffer(r, (VkDeviceSize)cap * sizeof(dai_particle), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                            &nb, true)) { r->particle_count = 0; return; }
        vkDeviceWaitIdle(r->dev);
        vk_free_buffer(r, &r->particles);
        r->particles = nb;
        r->particle_capacity = cap;
    }
    std::memcpy(r->particles.mapped, particles, (size_t)count * sizeof(dai_particle));
    r->particle_count = count;
}

void dai_render_fog(dai_renderer *r, float density, dai_vec3 color) {
    if (!r) return;
    r->fog_density = density;
    r->fog_color[0]=color.x; r->fog_color[1]=color.y; r->fog_color[2]=color.z;
}

void dai_render_shadow_extent(dai_renderer *r, float radius) { if (r && radius > 0.1f) r->shadow_radius = radius; }
void dai_render_exposure(dai_renderer *r, float e) { if (r && e > 0.0f) r->exposure = e; }

dai_result dai_render_resize(dai_renderer *r, uint32_t width, uint32_t height) {
    if (!r || !width || !height) return DAI_ERR_INVALID_ARG;
    if (r->width == width && r->height == height) return DAI_OK;

    // Why this has to exist: the finished frame gets blitted onto the window,
    // stretched from the render resolution to the window size. Leave the render
    // resolution fixed and a maximised window shows a picture that is both the
    // wrong shape - a 16:9 frame smeared across a 21:9 monitor - and soft,
    // because 17 pixel text scaled up 2.4x is a smear of white. Following the
    // window is what makes it sharp and correctly proportioned.
    //
    // Dynamic rendering makes this cheap: there is no render pass and no
    // framebuffer to rebuild, only three images and the readback buffer.
    vkDeviceWaitIdle(r->dev);

    for (auto v : { r->color_ms_view, r->color_rt_view, r->depth_view })
        if (v) vkDestroyImageView(r->dev, v, nullptr);
    r->color_ms_view = r->color_rt_view = r->depth_view = VK_NULL_HANDLE;
    if (r->color_ms) { vkDestroyImage(r->dev, r->color_ms, nullptr); vkFreeMemory(r->dev, r->color_ms_mem, nullptr); }
    if (r->color_rt) { vkDestroyImage(r->dev, r->color_rt, nullptr); vkFreeMemory(r->dev, r->color_rt_mem, nullptr); }
    if (r->depth)    { vkDestroyImage(r->dev, r->depth, nullptr);    vkFreeMemory(r->dev, r->depth_mem, nullptr); }
    r->color_ms = r->color_rt = r->depth = VK_NULL_HANDLE;
    r->color_ms_mem = r->color_rt_mem = r->depth_mem = VK_NULL_HANDLE;
    // The post chain's images are the frame's size too, and its descriptor
    // sets point at color_rt's view - which was just destroyed. Leave them and
    // the first post-fx frame after a resize samples freed memory.
    vk_post_free_targets(r);
    vk_free_buffer(r, &r->readback);

    const uint32_t old_w = r->width, old_h = r->height;
    r->width = width;
    r->height = height;

    auto rebuild = [&](uint32_t w, uint32_t h) -> bool {
        if (!make_image(r, w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                        VK_IMAGE_USAGE_SAMPLED_BIT,
                        VK_IMAGE_ASPECT_COLOR_BIT, &r->color_rt, &r->color_rt_mem, &r->color_rt_view))
            return false;
        if (r->samples != VK_SAMPLE_COUNT_1_BIT &&
            !make_image(r, w, h, VK_FORMAT_R8G8B8A8_UNORM, r->samples,
                        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT,
                        &r->color_ms, &r->color_ms_mem, &r->color_ms_view))
            return false;
        if (!make_image(r, w, h, VK_FORMAT_D32_SFLOAT, r->samples,
                        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT,
                        &r->depth, &r->depth_mem, &r->depth_view))
            return false;
        VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        if (!vk_make_buffer(r, (VkDeviceSize)w * h * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                            host, &r->readback, false))
            return false;
        // Rebuilt at the NEW size and re-pointed at the new color_rt view. If
        // the chain never initialised there is nothing to rebuild and the
        // resize still succeeds - post_ready stays false and post-fx stays off.
        if (r->post_ready && !vk_post_make_targets(r)) {
            r->post_ready = false;
            return false;
        }
        return true;
    };

    if (!rebuild(width, height)) {
        // Out of memory at the new size is survivable; a renderer with no
        // targets at all is not. Go back to what was working.
        r->width = old_w;
        r->height = old_h;
        if (!rebuild(old_w, old_h)) return DAI_ERR_STATE;
        return DAI_ERR_OUT_OF_MEMORY;
    }

    // There is no finished frame at the new size yet, so nothing may be read
    // back or presented until the next one is drawn.
    r->have_frame = false;
    return DAI_OK;
}

void dai_render_ortho(dai_renderer *r, float half_height) {
    if (r) r->ortho_size = half_height > 0.0f ? half_height : 0.0f;
}

void dai_render_ortho2(dai_renderer *r, float half_height) {
    if (r) r->view2_ortho = half_height > 0.0f ? half_height : 0.0f;
}

void dai_render_camera2(dai_renderer *r, dai_vec3 eye, dai_vec3 target, dai_vec3 up,
                        float fov_deg) {
    if (!r) return;
    r->view2_eye[0]=eye.x; r->view2_eye[1]=eye.y; r->view2_eye[2]=eye.z;
    r->view2_target[0]=target.x; r->view2_target[1]=target.y; r->view2_target[2]=target.z;
    r->view2_up[0]=up.x; r->view2_up[1]=up.y; r->view2_up[2]=up.z;
    r->view2_fov = fov_deg;
}

void dai_render_world_clip2(dai_renderer *r, float x, float y, float w, float h) {
    if (!r) return;
    if (w <= 0.0f || h <= 0.0f) { r->view2_active = 0; return; }
    if (x < 0.0f) { w += x; x = 0.0f; }
    if (y < 0.0f) { h += y; y = 0.0f; }
    if (x + w > (float)r->width)  w = (float)r->width - x;
    if (y + h > (float)r->height) h = (float)r->height - y;
    r->view2_clip[0] = x; r->view2_clip[1] = y;
    r->view2_clip[2] = w; r->view2_clip[3] = h;
    r->view2_active = 1;
}

void dai_render_world_clip(dai_renderer *r, float x, float y, float w, float h) {
    if (!r) return;
    if (w <= 0.0f || h <= 0.0f) { r->world_clip[2] = r->world_clip[3] = 0.0f; return; }
    // Clamp to the frame: a window half off the right edge clips, not wraps.
    if (x < 0.0f) { w += x; x = 0.0f; }
    if (y < 0.0f) { h += y; y = 0.0f; }
    if (x + w > (float)r->width)  w = (float)r->width - x;
    if (y + h > (float)r->height) h = (float)r->height - y;
    r->world_clip[0] = x; r->world_clip[1] = y;
    r->world_clip[2] = w; r->world_clip[3] = h;
}

dai_result dai_render_readback(dai_renderer *r, uint8_t *rgba, size_t size) {
    if (!r || !rgba) return DAI_ERR_INVALID_ARG;
    if (!r->have_frame) return DAI_ERR_STATE;
    size_t need = (size_t)r->width * r->height * 4;
    if (size < need) return DAI_ERR_INVALID_ARG;
    void *p = nullptr;
    if (vkMapMemory(r->dev, r->readback.mem, 0, need, 0, &p) != VK_SUCCESS) return DAI_ERR_STATE;
    std::memcpy(rgba, p, need);
    vkUnmapMemory(r->dev, r->readback.mem);
    return DAI_OK;
}

dai_result dai_render_write_ppm(dai_renderer *r, const char *path) {
    if (!r || !path) return DAI_ERR_INVALID_ARG;
    std::vector<uint8_t> px((size_t)r->width * r->height * 4);
    dai_result rr = dai_render_readback(r, px.data(), px.size());
    if (rr != DAI_OK) return rr;
    return daiimg::write_ppm_rgb(path, px.data(), r->width, r->height) ? DAI_OK : DAI_ERR_FILE;
}

dai_result dai_render_write_png(dai_renderer *r, const char *path) {
    if (!r || !path) return DAI_ERR_INVALID_ARG;
    std::vector<uint8_t> px((size_t)r->width * r->height * 4);
    dai_result rr = dai_render_readback(r, px.data(), px.size());
    if (rr != DAI_OK) return rr;
    return daiimg::write_png_rgb(path, px.data(), r->width, r->height) ? DAI_OK : DAI_ERR_FILE;
}

} // extern "C"
