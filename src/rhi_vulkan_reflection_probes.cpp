// Daidalos - Vulkan backend: reflection probes (include/dai_reflection_probes.h).
// Holds the pictures the shaders read; taking them is rhi_vulkan_reflection_take.cpp.

#include "rhi_vulkan_reflection_probes.hpp"

#include "dai_reflection_probes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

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

// Room for a picture per box. The descriptors always need an image, so at least
// one tiny cube exists. `kept` says per box which shown picture it takes over,
// empty for none. nullptr when there is no memory.
dai_probe_pictures *build_room(dai_renderer *r, const std::vector<GpuBox> &boxes, uint32_t size,
                               const std::vector<int> &kept = {}) {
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
        return nullptr;
    }
    p->shown = boxes;
    p->size = size;
    fill_room(r, *p, r->reflection_probes, kept, size);
    return p;
}

// Shows `room` in place of what was there.
void install(dai_renderer *r, dai_probe_pictures *room) {
    write_descriptors(r, *room);
    release(r, r->reflection_probes);
    r->reflection_probes = room;
}

void drop_take(dai_renderer *r) {
    if (!r->probe_take) return;
    dai_probe_pictures *room = r->probe_take->target;
    vk_reflection_take_destroy(r, r->probe_take);
    r->probe_take = nullptr;
    if (room != r->reflection_probes) release(r, room);
}

// One face of the running take. A room that was built aside is shown when it is complete.
dai_result step_take(dai_renderer *r, const dai_render_instance *inst, uint32_t inst_count) {
    ReflectionTake *take = r->probe_take;
    const dai_result result = vk_reflection_take_face(r, take, inst, inst_count);
    if (result != DAI_OK) {
        drop_take(r);
        vk_reflection_probes_init(r);
        return result;
    }
    if (!vk_reflection_take_done(take)) return DAI_OK;
    if (take->target != r->reflection_probes) install(r, take->target);
    drop_take(r);
    return DAI_OK;
}

// `keep`: a box that was there before keeps its picture, and only the others are
// taken, once, a face per step: all six would not fit into a picture of a running game.
dai_result set_probes(dai_renderer *r, const dai_reflection_probe *probes, uint32_t count,
                      const dai_render_instance *inst, uint32_t inst_count, bool keep) {
    if (!r || (count && !probes) || (inst_count && !inst) || count > DAI_MAX_REFLECTION_PROBES)
        return DAI_ERR_INVALID_ARG;
    drop_take(r);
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
    dai_probe_pictures *room = build_room(r, boxes, size, kept);
    if (!room) return DAI_ERR_OUT_OF_MEMORY;
    if (carry) room->count = count;
    if (wanted.empty()) {
        install(r, room);
        return DAI_OK;
    }
    if (!carry) install(r, room);   // nothing worth showing meanwhile
    r->probe_take = vk_reflection_take_begin(room, std::move(sorted), std::move(wanted), carry ? 1 : ROUNDS);
    if (carry) return DAI_OK;
    dai_result result = DAI_OK;
    while (result == DAI_OK && r->probe_take) result = step_take(r, inst, inst_count);
    return result;
}

} // namespace

bool vk_reflection_probes_init(dai_renderer *r) {
    drop_take(r);
    dai_probe_pictures *room = build_room(r, { GpuBox{} }, 1);
    if (room) install(r, room);
    return room != nullptr;
}

void vk_reflection_probes_destroy(dai_renderer *r) {
    drop_take(r);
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

extern "C" int dai_render_reflection_probes_pending(const dai_renderer *r) { return r && r->probe_take ? 1 : 0; }

extern "C" dai_result dai_render_reflection_probes_step(dai_renderer *r, const dai_render_instance *inst,
                                                        uint32_t inst_count) {
    if (!r || (inst_count && !inst)) return DAI_ERR_INVALID_ARG;
    return r->probe_take ? step_take(r, inst, inst_count) : DAI_OK;
}
