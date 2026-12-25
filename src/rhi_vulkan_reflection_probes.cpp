// Daidalos - Vulkan backend: reflection probes (include/dai_reflection_probes.h).
// The renderer draws its own surroundings: six square frames per probe, copied
// into a cube and blurred level by level (rhi_vulkan_reflection_filter.cpp).

#include "rhi_vulkan_reflection_probes.hpp"

#include "dai_reflection_probes.h"

#include <algorithm>
#include <cstdio>

struct dai_probe_pictures {
    Image pictures;                 // one cube per probe, a level per roughness
    GpuBuffer boxes;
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

struct GpuBox {
    float center[4];
    float axis[3][4];       // w = half the size along it
};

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

// Room for `count` probes in place of what was there; not shown yet. The
// descriptors always need an image, so at least one tiny cube exists.
bool make_room(dai_renderer *r, const std::vector<GpuBox> &boxes, uint32_t size) {
    dai_probe_pictures *p = new dai_probe_pictures();
    ImageSpec s;
    s.type = VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
    s.format = r->hdr_format;
    s.width = s.height = size;
    s.layers = (uint32_t)boxes.size() * kCubeFaces;
    s.mips = size > 1 ? kReflectionLevels : 1;
    s.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    const size_t bytes = boxes.size() * sizeof(GpuBox);
    p->sampler = vk_smooth_sampler(r);
    if (!p->sampler || !vk_image_create(r, s, &p->pictures) ||
        !vk_make_buffer(r, bytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                        HOST_MEMORY, &p->boxes, true)) {
        release(r, p);
        std::snprintf(r->err, sizeof(r->err), "no memory for the reflection probes");
        return false;
    }
    std::memcpy(p->boxes.mapped, boxes.data(), bytes);
    {
        OutsideFrame commands(r);
        vk_image_transition(r->cmd, p->pictures.image, VK_IMAGE_LAYOUT_UNDEFINED,
                            VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    }
    write_descriptors(r, *p);
    release(r, r->reflection_probes);
    r->reflection_probes = p;
    return true;
}

// What the host has set for its own picture and gets back afterwards. A probe
// sees the scene without overlays, particles, falling rain and effects; the lamps keep their
// shadows, or they would shine through walls in the mirror only.
class HeldView {
public:
    explicit HeldView(dai_renderer *r)
        : r_(r), width_(r->width), height_(r->height), effects_(r->effects), postfx_(r->postfx),
          particles_(r->particle_count), lines_(r->lines_count), ui_(r->ui_vertex_count),
          rain_(r->rain), view2_(r->view2_active), ortho_(r->ortho_size), fov_(r->fov), znear_(r->znear), zfar_(r->zfar) {
        std::copy(r->eye, r->eye + 3, eye_);
        std::copy(r->target, r->target + 3, target_);
        std::copy(r->up, r->up + 3, up_);
        std::copy(r->world_clip, r->world_clip + 4, clip_);
        std::copy(r->lens_shift, r->lens_shift + 2, lens_shift_);
        std::fill(r->lens_shift, r->lens_shift + 2, 0.0f);
        r->particle_count = r->lines_count = r->ui_vertex_count = 0;
        r->rain = 0;
        r->view2_active = 0;
        r->ortho_size = 0;
        std::fill(r->world_clip, r->world_clip + 4, 0.0f);
        r->postfx = dai_postfx{};
        r->effects = dai_effects{};
        r->effects.enabled = effects_.enabled;
        r->effects.occlusion = DAI_OCCLUSION_OFF;
        r->effects.antialias = DAI_ANTIALIAS_OFF;
        r->effects.bloom = DAI_EFFECT_OFF;
        r->effects.light_shafts = DAI_EFFECT_OFF;
        r->effects.reflections = DAI_EFFECT_OFF;
        r->effects.spot_shadows = effects_.spot_shadows;
    }

    ~HeldView() {
        r_->particle_count = particles_; r_->lines_count = lines_; r_->ui_vertex_count = ui_;
        r_->rain = rain_;
        r_->view2_active = view2_;
        r_->ortho_size = ortho_; r_->fov = fov_; r_->znear = znear_; r_->zfar = zfar_;
        std::copy(eye_, eye_ + 3, r_->eye);
        std::copy(target_, target_ + 3, r_->target);
        std::copy(up_, up_ + 3, r_->up);
        std::copy(clip_, clip_ + 4, r_->world_clip);
        std::copy(lens_shift_, lens_shift_ + 2, r_->lens_shift);
        r_->postfx = postfx_;
        r_->effects = effects_;
        dai_render_resize(r_, width_, height_);
        r_->have_frame = false;
    }
    HeldView(const HeldView &) = delete;
    HeldView &operator=(const HeldView &) = delete;

private:
    dai_renderer *r_;
    uint32_t width_, height_;
    dai_effects effects_;
    dai_postfx postfx_;
    uint32_t particles_, lines_, ui_;
    float rain_;
    int view2_;
    float ortho_, fov_, znear_, zfar_;
    float eye_[3], target_[3], up_[3], clip_[4], lens_shift_[2];
};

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

dai_result capture(dai_renderer *r, const std::vector<dai_reflection_probe> &probes, const ReflectionFilter &filter,
                   const dai_render_instance *inst, uint32_t inst_count) {
    dai_probe_pictures *p = r->reflection_probes;
    for (int round = 0; round < ROUNDS; ++round) {
        for (uint32_t i = 0; i < probes.size(); ++i) {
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
                         const dai_render_instance *inst, uint32_t inst_count) {
    const uint32_t size = picture_size(r);
    HeldView held(r);
    ReflectionFilter filter;
    dai_result result = dai_render_resize(r, size, size);
    if (result == DAI_OK && !vk_reflection_filter_create(r, size, &filter)) result = DAI_ERR_OUT_OF_MEMORY;
    r->reflection_probes->capturing = true;
    if (result == DAI_OK) result = capture(r, probes, filter, inst, inst_count);
    r->reflection_probes->capturing = false;
    vk_reflection_filter_destroy(r, &filter);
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
    if (!make_room(r, boxes, picture_size(r))) return DAI_ERR_OUT_OF_MEMORY;
    const dai_result result = take_pictures(r, sorted, inst, inst_count);
    if (result != DAI_OK) vk_reflection_probes_init(r);
    return result;
}
