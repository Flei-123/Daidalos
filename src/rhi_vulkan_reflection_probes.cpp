// Daidalos - Vulkan backend: reflection probes (include/dai_reflection_probes.h).
// The renderer draws its own surroundings: six square frames per probe, copied
// into a cube and blurred level by level (rhi_vulkan_reflection_filter.cpp).

#include "rhi_vulkan_reflection_probes.hpp"
#include "rhi_vulkan_held_view.hpp"

#include "dai_reflection_probes.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

struct GpuBox {
    float center[4];
    float axis[3][4];       // w = half the size along it
};

}  // namespace

struct dai_probe_pictures {
    Image pictures;                 // one cube per probe, a level per roughness
    GpuBuffer boxes;
    std::vector<GpuBox> shown;      // what `boxes` holds, to know a probe again
    uint32_t size = 0;              // of one face
    VkSampler sampler = VK_NULL_HANDLE;
    uint32_t count = 0;             // probes the shaders may use
    bool capturing = false;
};

namespace {

// binding numbers of set 0, see shaders/include/reflection_probes.glsl
enum { BIND_REFLECTIONS = 9, BIND_BOXES = 10 };

// The first round has nothing to reflect yet; in the second, metal seen in
// metal is lit as well.
const int ROUNDS = 2;

uint32_t picture_size(const dai_renderer *r) {
    if (r->quality <= DAI_QUALITY_LOW) return 128;
    return r->quality == DAI_QUALITY_MEDIUM ? 256 : 512;
}

dai_vec3 turned(const dai_quat &q, const dai_vec3 &v) {
    const dai_vec3 u{ q.x, q.y, q.z };
    const dai_vec3 t{ 2 * (u.y * v.z - u.z * v.y), 2 * (u.z * v.x - u.x * v.z), 2 * (u.x * v.y - u.y * v.x) };
    return dai_vec3{ v.x + q.w * t.x + u.y * t.z - u.z * t.y, v.y + q.w * t.y + u.z * t.x - u.x * t.z,
                     v.z + q.w * t.z + u.x * t.y - u.y * t.x };
}

GpuBox gpu_box(const dai_reflection_probe &p) {
    const dai_vec3 axes[3] = { turned(p.rotation, { 1, 0, 0 }), turned(p.rotation, { 0, 1, 0 }),
                               turned(p.rotation, { 0, 0, 1 }) };
    const float size[3] = { p.size.x, p.size.y, p.size.z };
    GpuBox b{ { p.center.x, p.center.y, p.center.z, 0 }, {} };
    for (int a = 0; a < 3; ++a) {
        b.axis[a][0] = axes[a].x; b.axis[a][1] = axes[a].y; b.axis[a][2] = axes[a].z;
        b.axis[a][3] = std::fabs(size[a]) * 0.5f;
    }
    return b;
}

float volume(const dai_reflection_probe &p) { return std::fabs(p.size.x * p.size.y * p.size.z); }

void write_descriptors(dai_renderer *r, const dai_probe_pictures &p) {
    const VkDescriptorImageInfo image{ p.sampler, p.pictures.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorBufferInfo boxes{ p.boxes.buf, 0, VK_WHOLE_SIZE };
    VkWriteDescriptorSet w[2]{};
    for (VkWriteDescriptorSet &one : w) {
        one = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        one.descriptorCount = 1;
    }
    w[0].dstBinding = BIND_REFLECTIONS; w[0].pImageInfo = &image;
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w[1].dstBinding = BIND_BOXES; w[1].pBufferInfo = &boxes;
    w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    vk_frame_sets_write(r, w, 2);
}

void release(dai_renderer *r, dai_probe_pictures *p) {
    if (!p) return;
    vk_image_destroy(r, &p->pictures);
    vk_free_buffer(r, &p->boxes);
    if (p->sampler) vkDestroySampler(r->dev, p->sampler, nullptr);
    delete p;
}

// Where `box` stood before, or -1.
int place_of(const dai_probe_pictures *p, const GpuBox &box) {
    for (uint32_t i = 0; p && i < p->count; ++i)
        if (!std::memcmp(&p->shown[i], &box, sizeof(box))) return (int)i;
    return -1;
}

// Black first, so a picture not taken yet never shows old memory; then the
// pictures of the `kept` probes move over from `old`.
void fill_room(dai_renderer *r, const dai_probe_pictures &p, const dai_probe_pictures *old,
               const std::vector<int> &kept, uint32_t size) {
    OutsideFrame commands(r);
    vk_image_transition(r->cmd, p.pictures.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    const VkClearColorValue black{};
    const VkImageSubresourceRange all{ VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS,
                                       0, VK_REMAINING_ARRAY_LAYERS };
    vkCmdClearColorImage(r->cmd, p.pictures.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &all);
    std::vector<VkImageCopy> copies;
    for (uint32_t i = 0; i < kept.size(); ++i) {
        if (kept[i] < 0) continue;
        for (uint32_t level = 0; level < kReflectionLevels && (size >> level); ++level) {
            VkImageCopy c{};
            c.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, (uint32_t)kept[i] * kCubeFaces, kCubeFaces };
            c.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, i * kCubeFaces, kCubeFaces };
            c.extent = { size >> level, size >> level, 1 };
            copies.push_back(c);
        }
    }
    if (!copies.empty()) {
        vk_image_transition(r->cmd, old->pictures.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
        vkCmdCopyImage(r->cmd, old->pictures.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, p.pictures.image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (uint32_t)copies.size(), copies.data());
    }
    vk_image_transition(r->cmd, p.pictures.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
}

// Room for `count` probes in place of what was there; not shown yet. The
// descriptors always need an image, so at least one tiny cube exists. `kept`
// says per box which old picture it takes over, empty for none.
bool make_room(dai_renderer *r, const std::vector<GpuBox> &boxes, uint32_t size, const std::vector<int> &kept = {}) {
    dai_probe_pictures *p = new dai_probe_pictures();
    ImageSpec s;
    s.type = VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
    s.format = r->hdr_format;
    s.width = s.height = size;
    s.layers = (uint32_t)boxes.size() * kCubeFaces;
    s.mips = size > 1 ? kReflectionLevels : 1;
    s.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
              VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const size_t bytes = boxes.size() * sizeof(GpuBox);
    p->sampler = vk_smooth_sampler(r);
    if (!p->sampler || !vk_image_create(r, s, &p->pictures) ||
        !vk_make_filled_buffer(r, boxes.data(), bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &p->boxes)) {
        release(r, p);
        std::snprintf(r->err, sizeof(r->err), "no memory for the reflection probes");
        return false;
    }
    p->shown = boxes;
    p->size = size;
    fill_room(r, *p, r->reflection_probes, kept, size);
    write_descriptors(r, *p);
    release(r, r->reflection_probes);
    r->reflection_probes = p;
    return true;
}

// A probe sees the scene without overlays, particles, falling rain and effects; the
// lamps keep their shadows, or they would shine through walls in the mirror only.
void leave_out_effects(dai_renderer *r, const dai_effects &hosts) {
    r->particle_count = r->ui_vertex_count = 0;
    r->rain = 0;
    r->effects = dai_effects{};
    r->effects.enabled = hosts.enabled;
    r->effects.occlusion = DAI_OCCLUSION_OFF;
    r->effects.antialias = DAI_ANTIALIAS_OFF;
    r->effects.bloom = DAI_EFFECT_OFF;
    r->effects.light_shafts = DAI_EFFECT_OFF;
    r->effects.reflections = DAI_EFFECT_OFF;
    r->effects.spot_shadows = hosts.spot_shadows;
}

void look_along(dai_renderer *r, const dai_vec3 &from, uint32_t face) {
    static const dai_vec3 FORWARD[kCubeFaces] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 },
                                                  { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
    static const dai_vec3 UP[kCubeFaces] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 0, -1 },
                                             { 0, 0, 1 }, { 0, 1, 0 }, { 0, 1, 0 } };
    const dai_vec3 &f = FORWARD[face];
    const float NEAREST = 0.05f, FARTHEST = 100000.0f;  // a valley is in it, too; windows.h defines NEAR and FAR
    dai_render_camera(r, from, { from.x + f.x, from.y + f.y, from.z + f.z }, UP[face], 90.0f, NEAREST, FARTHEST);
}

// Cube faces are seen from outside the cube, so every one of them is the mirror
// image of what a camera in the middle takes.
void keep_face(dai_renderer *r, const ReflectionFilter &f, uint32_t face) {
    const int32_t size = (int32_t)f.size;
    VkImageBlit b{};
    b.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    b.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, face, 1 };
    b.srcOffsets[0] = { size, 0, 0 };
    b.srcOffsets[1] = { 0, size, 1 };
    b.dstOffsets[1] = { size, size, 1 };
    OutsideFrame commands(r);
    if (face == 0) vk_image_transition(r->cmd, f.raw.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    vk_image_transition(r->cmd, r->hdr.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vkCmdBlitImage(r->cmd, r->hdr.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, f.raw.image, VK_IMAGE_LAYOUT_GENERAL,
                   1, &b, VK_FILTER_NEAREST);
    vk_image_transition(r->cmd, f.raw.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
}

// Draws and blurs the probes listed in `wanted`.
dai_result capture(dai_renderer *r, const std::vector<dai_reflection_probe> &probes, const std::vector<uint32_t> &wanted,
                   int rounds, const ReflectionFilter &filter, const dai_render_instance *inst, uint32_t inst_count) {
    dai_probe_pictures *p = r->reflection_probes;
    for (int round = 0; round < rounds; ++round) {
        for (uint32_t i : wanted) {
            for (uint32_t face = 0; face < kCubeFaces; ++face) {
                look_along(r, probes[i].center, face);
                const dai_result drawn = dai_render_frame(r, inst, inst_count);
                if (drawn != DAI_OK) return drawn;
                keep_face(r, filter, face);
            }
            if (!vk_reflection_filter_run(r, filter, p->pictures, i)) return DAI_ERR_OUT_OF_MEMORY;
        }
        p->count = (uint32_t)probes.size();
    }
    return DAI_OK;
}

dai_result take_pictures(dai_renderer *r, const std::vector<dai_reflection_probe> &probes,
                         const std::vector<uint32_t> &wanted, int rounds, const dai_render_instance *inst,
                         uint32_t inst_count) {
    const uint32_t size = picture_size(r), width = r->width, height = r->height;
    const HeldView held(r);
    leave_out_effects(r, held.effects());
    ReflectionFilter filter;
    // The faces are drawn into a corner of the frame's targets: rebuilding those twice
    // cost 15 ms in a running game. Only a smaller frame has to grow.
    dai_result result = dai_render_resize(r, std::max(width, size), std::max(height, size));
    r->world_clip[2] = r->world_clip[3] = (float)size;         // HeldView puts it back
    if (result == DAI_OK && !vk_reflection_filter_create(r, size, &filter)) result = DAI_ERR_OUT_OF_MEMORY;
    r->reflection_probes->capturing = true;
    if (result == DAI_OK) result = capture(r, probes, wanted, rounds, filter, inst, inst_count);
    r->reflection_probes->capturing = false;
    vk_reflection_filter_destroy(r, &filter);
    dai_render_resize(r, width, height);
    r->have_frame = false;
    return result;
}

// `keep`: a box that was there before keeps its picture, and only the others
// are taken, once: a second round would not fit into a picture of a running game.
dai_result set_probes(dai_renderer *r, const dai_reflection_probe *probes, uint32_t count,
                      const dai_render_instance *inst, uint32_t inst_count, bool keep) {
    if (!r || (count && !probes) || (inst_count && !inst) || count > DAI_MAX_REFLECTION_PROBES)
        return DAI_ERR_INVALID_ARG;
    if (!count) {
        if (!vk_reflection_probes_active(r)) return DAI_OK;
        return vk_reflection_probes_init(r) ? DAI_OK : DAI_ERR_OUT_OF_MEMORY;
    }
    std::vector<dai_reflection_probe> sorted(probes, probes + count);
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const dai_reflection_probe &a, const dai_reflection_probe &b) { return volume(a) < volume(b); });
    std::vector<GpuBox> boxes;
    for (const dai_reflection_probe &p : sorted) boxes.push_back(gpu_box(p));
    // old pictures of another size cannot be moved over
    const uint32_t size = picture_size(r);
    const bool carry = keep && r->reflection_probes->size == size;
    std::vector<int> kept;
    std::vector<uint32_t> wanted;
    for (uint32_t i = 0; i < boxes.size(); ++i) {
        kept.push_back(carry ? place_of(r->reflection_probes, boxes[i]) : -1);
        if (kept.back() < 0) wanted.push_back(i);
    }
    if (!make_room(r, boxes, size, kept)) return DAI_ERR_OUT_OF_MEMORY;
    if (carry) r->reflection_probes->count = count;
    if (wanted.empty()) return DAI_OK;
    const dai_result result = take_pictures(r, sorted, wanted, carry ? 1 : ROUNDS, inst, inst_count);
    if (result != DAI_OK) vk_reflection_probes_init(r);
    return result;
}

} // namespace

bool vk_reflection_probes_init(dai_renderer *r) { return make_room(r, { GpuBox{} }, 1); }

void vk_reflection_probes_destroy(dai_renderer *r) {
    release(r, r->reflection_probes);
    r->reflection_probes = nullptr;
}

bool vk_reflection_probes_active(const dai_renderer *r) { return r->reflection_probes->count > 0; }
bool vk_reflection_probes_capturing(const dai_renderer *r) { return r->reflection_probes->capturing; }

void vk_reflection_probes_uniforms(const dai_renderer *r, FrameUBO *u) {
    u->reflections[0] = (float)r->reflection_probes->count;
    u->reflections[1] = (float)(kReflectionLevels - 1);
    u->reflections[2] = r->reflection_probes->capturing ? 1.0f : 0.0f;
}

extern "C" dai_result dai_render_reflection_probes(dai_renderer *r, const dai_reflection_probe *probes, uint32_t count,
                                                   const dai_render_instance *inst, uint32_t inst_count) {
    return set_probes(r, probes, count, inst, inst_count, false);
}

extern "C" dai_result dai_render_reflection_probes_update(dai_renderer *r, const dai_reflection_probe *probes,
                                                          uint32_t count, const dai_render_instance *inst,
                                                          uint32_t inst_count) {
    return set_probes(r, probes, count, inst, inst_count, true);
}
