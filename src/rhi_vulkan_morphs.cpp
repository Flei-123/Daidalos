#include "rhi_vulkan_morphs.hpp"

#include "dai_morph.h"
#include "half_float.hpp"
#include "rhi_vulkan.hpp"

#include <algorithm>
#include <cstdio>

namespace {

const uint32_t BIND_MORPHS = 21, BIND_FACES = 22;       // set 0
const size_t   MAX_ENTRIES = 1u << 24;                  // dai_vertex::cap, a float, counts them exactly up to here
const size_t   FIRST_ENTRIES = 1024;

uint32_t halves(float a, float b) { return half_float(a) | (uint32_t)half_float(b) << 16; }

// The inverse of half_float().
float whole(uint16_t h) {
    const int exponent = h >> 10 & 31, digits = h & 1023;
    const float size = exponent ? std::ldexp(1.0f + digits / 1024.0f, exponent - 15) : std::ldexp((float)digits, -24);
    return h & 0x8000 ? -size : size;
}

MorphEntry pack(const dai_morph &shape, uint32_t i, uint32_t number) {
    const dai_vec3 &m = shape.moves[i], t = shape.turns ? shape.turns[i] : dai_vec3{ 0, 0, 0 };
    return { { halves(m.x, m.y), halves(m.z, t.x), halves(t.y, t.z), number } };
}

bool are_valid(const dai_morph *shapes, uint32_t count, uint32_t vertices) {
    if (count > 0xFFFF) return false;
    for (uint32_t s = 0; s < count; ++s) {
        if (shapes[s].count && (!shapes[s].vertices || !shapes[s].moves)) return false;
        for (uint32_t i = 0; i < shapes[s].count; ++i) if (shapes[s].vertices[i] >= vertices) return false;
    }
    return true;
}

// Sorted by vertex; `first` says where each one starts, with the end as a last item.
std::vector<MorphEntry> by_vertex(const dai_morph *shapes, uint32_t count, uint32_t vertices, std::vector<uint32_t> *first) {
    first->assign(vertices + 1, 0);
    for (uint32_t s = 0; s < count; ++s)
        for (uint32_t i = 0; i < shapes[s].count; ++i) ++(*first)[shapes[s].vertices[i] + 1];
    for (uint32_t v = 0; v < vertices; ++v) (*first)[v + 1] += (*first)[v];
    std::vector<MorphEntry> out(first->back());
    std::vector<uint32_t> next = *first;
    for (uint32_t s = 0; s < count; ++s)
        for (uint32_t i = 0; i < shapes[s].count; ++i) {
            const uint32_t v = shapes[s].vertices[i], at = next[v]++;
            out[at] = pack(shapes[s], i, s);
            out[at][3] |= std::min((*first)[v + 1] - at - 1, 0xFFFFu) << 16;
        }
    return out;
}

void show(dai_renderer *r, uint32_t binding, const GpuBuffer &buffer, VkDescriptorSet only) {
    const VkDescriptorBufferInfo info{ buffer.buf, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstSet = only; w.dstBinding = binding; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    w.pBufferInfo = &info;
    if (only) vkUpdateDescriptorSets(r->dev, 1, &w, 0, nullptr);
    else vk_frame_sets_write(r, &w, 1);
}

bool reserve(dai_renderer *r, size_t entries) {
    MorphStore &m = r->morphs;
    if (m.card.size >= entries * sizeof(MorphEntry)) return true;
    size_t room = std::max((size_t)m.card.size / sizeof(MorphEntry), FIRST_ENTRIES);
    while (room < entries) room *= 2;
    GpuBuffer fresh{};
    if (!vk_make_card_buffer(r, room * sizeof(MorphEntry), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &fresh)) return false;
    vk_frames_wait(r);
    vk_free_buffer(r, &m.card);
    m.card = fresh;
    vk_upload(r, m.card, 0, m.entries.data(), m.entries.size() * sizeof(MorphEntry));
    show(r, BIND_MORPHS, m.card, VK_NULL_HANDLE);
    return true;
}

// A mesh keeps its range as it keeps its vertices: the reload of a model asks for the same.
bool take_range(dai_renderer *r, MeshEntry *e, uint32_t count) {
    if (e->morph_cap >= count) return true;
    const size_t first = r->morphs.entries.size();
    if (first + count >= MAX_ENTRIES || !reserve(r, first + count)) return false;
    r->morphs.entries.resize(first + count);
    e->first_morph = (uint32_t)first;
    e->morph_cap = count;
    return true;
}

} // namespace

bool vk_morphs_init(dai_renderer *r) { return reserve(r, FIRST_ENTRIES); }
void vk_morphs_destroy(dai_renderer *r) { vk_free_buffer(r, &r->morphs.card); }

bool vk_faces_create(dai_renderer *r, FrameSlot *s) {
    const std::vector<float> rest(MAX_FACE_WEIGHTS, 0.0f);
    if (!vk_make_filled_buffer(r, rest.data(), rest.size() * sizeof(float), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &s->faces)) return false;
    show(r, BIND_FACES, s->faces, s->dset);
    return true;
}

void vk_faces_upload(dai_renderer *r, const FrameSlot &s) {
    vk_upload(r, s.faces, 0, r->faces.data(), r->faces.size() * sizeof(float));
}

uint64_t vk_face_mark(const dai_renderer *r, uint32_t face, uint32_t shapes) {
    const float STEPS = 12;         // a jaw goes down 3 cm: 2.5 mm each
    uint64_t mark = kHashSeed;
    if (!face) return 0;
    for (size_t i = face - 1; i < std::min(r->faces.size(), (size_t)face - 1 + shapes); ++i) {
        const int32_t step = (int32_t)std::lround(r->faces[i] * STEPS);
        mark = vk_hash(&step, sizeof(step), mark);
    }
    return mark;
}

void vk_add_shapes(const dai_renderer *r, uint32_t face, float cap, float p[3]) {
    if (!face || cap < 0.5f) return;
    size_t at = (size_t)(cap + 0.5f) - 1;
    for (uint32_t left = 1; left && at < r->morphs.entries.size(); ++at) {
        const MorphEntry &e = r->morphs.entries[at];
        left = e[3] >> 16;
        const size_t shape = face - 1 + (e[3] & 0xFFFF);
        const float weight = shape < r->faces.size() ? r->faces[shape] : 0.0f;
        if (weight == 0.0f) continue;
        p[0] += weight * whole((uint16_t)e[0]);
        p[1] += weight * whole((uint16_t)(e[0] >> 16));
        p[2] += weight * whole((uint16_t)e[1]);
    }
}

extern "C" {

int dai_render_mesh_morphs(dai_renderer *r, dai_mesh mesh, uint32_t level, const dai_morph *shapes, uint32_t count) {
    if (!r || mesh < DAI_MESH_BUILTIN_COUNT || mesh >= r->meshes.size() || level > r->meshes[mesh].lod_count) return 0;
    MeshEntry &e = r->meshes[level ? r->meshes[mesh].lod_mesh[level - 1] : mesh];
    if (!e.alive || (count && !shapes) || !are_valid(shapes, count, e.vertex_count)) {
        std::snprintf(r->err, sizeof(r->err), "shapes that do not fit their mesh");
        return 0;
    }
    std::vector<uint32_t> first;
    const std::vector<MorphEntry> entries = by_vertex(shapes, count, e.vertex_count, &first);
    if (!take_range(r, &e, (uint32_t)entries.size())) {
        std::snprintf(r->err, sizeof(r->err), "out of memory for the shapes of a mesh");
        return 0;
    }
    std::copy(entries.begin(), entries.end(), r->morphs.entries.begin() + e.first_morph);
    vk_upload(r, r->morphs.card, e.first_morph * sizeof(MorphEntry), entries.data(), entries.size() * sizeof(MorphEntry));
    dai_vertex *vertices = r->vertices.at((size_t)e.vertex_offset);
    for (uint32_t v = 0; v < e.vertex_count; ++v)
        vertices[v].cap = first[v + 1] > first[v] ? (float)(e.first_morph + first[v] + 1) : 0.0f;
    vk_upload(r, r->vbo, e.vertex_offset * sizeof(dai_vertex), vertices, e.vertex_count * sizeof(dai_vertex));
    e.shapes = entries.empty() ? 0 : count;
    e.version = ++r->content_version;
    return 1;
}

void dai_render_faces(dai_renderer *r, const float *weights, uint32_t count) {
    if (!r || (count && !weights)) return;
    r->faces.assign(weights, weights + std::min(count, MAX_FACE_WEIGHTS));
    r->face_hash = vk_hash(r->faces.data(), r->faces.size() * sizeof(float));
}

uint32_t dai_render_max_face_weights(dai_renderer *r) { return r ? MAX_FACE_WEIGHTS : 0; }

} // extern "C"
