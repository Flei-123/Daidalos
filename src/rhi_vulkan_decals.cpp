#include "rhi_vulkan_decals.hpp"

#include "dai_decals.h"
#include "dai_vecmath.hpp"
#include "rhi_vulkan_decal_cells.hpp"
#include "rhi_vulkan_picture_layers.hpp"
#include "rhi_vulkan_upload.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace {

enum { BIND_CELLS = 16, BIND_COLOR = 17, BIND_NORMAL = 18, BIND_ORM = 19, BIND_SAMPLER = 20 };     // set 0
enum { COLOR, NORMAL, ORM, PICTURES };

const float THINNEST = 1e-3f, WIDEST = 20.0f;   // metres; a wider one would fill the table alone
const uint32_t PICTURE_SIZE = 512;
const uint64_t PICTURE_BUDGET = 96ull << 20;

// std430, matching Decal in shaders/include/decals.glsl
struct GpuDecal {
    float to_box[3][4];     // world to -1..1 along each axis
    float color[4];         // w = opacity
    float roughness, metallic, relief;
    uint32_t group;
    int32_t layer[PICTURES];    // -1 = none
    uint32_t pad;
};
static_assert(sizeof(GpuDecal) == 96, "std430");

const VkDeviceSize DECALS_AT = sizeof(DecalCells);

} // namespace

struct dai_decal_pass {
    std::vector<dai_decal> wanted;
    PictureLayers *pictures[PICTURES] = {};
    VkImageView bound[PICTURES] = {};       // what set 0 points at
    GpuBuffer buffers[FRAMES_IN_FLIGHT];
    DecalCells cells;
    bool stale[FRAMES_IN_FLIGHT];       // the shaders always look, so no decals means empty buckets
};

namespace {

bool usable(const dai_renderer *r, const dai_decal &d) {
    return d.opacity > 0.0f && d.material < r->materials.size();
}

dai_texture picture_of(const dai_renderer *r, const dai_decal &d, int which) {
    const uint32_t maps[PICTURES] = { MAP_BASE_COLOR, MAP_NORMAL, MAP_ORM };
    const dai_texture t = r->materials[d.material].tex[maps[which]];
    return t < r->textures.size() ? t : 0;
}

DecalBox box_of(const dai_decal &d) {
    DecalBox b;
    const dai_vec3 axes[3] = { daimath::rotate(d.rotation, { 1, 0, 0 }), daimath::rotate(d.rotation, { 0, 1, 0 }),
                               daimath::rotate(d.rotation, { 0, 0, 1 }) };
    const float half[3] = { d.half_extent.x, d.half_extent.y, d.half_extent.z };
    const float middle[3] = { d.position.x, d.position.y, d.position.z };
    for (int i = 0; i < 3; ++i) {
        const float axis[3] = { axes[i].x, axes[i].y, axes[i].z };
        std::copy_n(axis, 3, b.axis[i]);
        b.half[i] = std::min(std::max(std::fabs(half[i]), THINNEST), WIDEST);
        b.middle[i] = middle[i];
    }
    return b;
}

GpuDecal packed(const dai_renderer *r, const dai_decal &d, const DecalBox &box) {
    const dai_decal_pass &pass = *r->decal_pass;
    const MaterialPush &look = r->materials[d.material].p;
    GpuDecal g{};
    for (int i = 0; i < 3; ++i) {
        float away = 0;
        for (int a = 0; a < 3; ++a) {
            g.to_box[i][a] = box.axis[i][a] / (i == 0 && d.half_extent.x < 0 ? -box.half[i] : box.half[i]);
            away += g.to_box[i][a] * box.middle[a];
        }
        g.to_box[i][3] = -away;
    }
    const float tint[3] = { d.color.x, d.color.y, d.color.z };
    for (int c = 0; c < 3; ++c) g.color[c] = look.base_color[c] * tint[c];
    g.color[3] = std::min(d.opacity, 1.0f);
    g.metallic = look.scalars[0];
    g.roughness = look.scalars[1];
    g.relief = look.scalars[2];
    g.group = d.group;
    for (int p = 0; p < PICTURES; ++p) g.layer[p] = (int32_t)vk_picture_layers_layer(pass.pictures[p], picture_of(r, d, p));
    return g;
}

void bind_pictures(dai_renderer *r) {
    dai_decal_pass &pass = *r->decal_pass;
    for (int p = 0; p < PICTURES; ++p) {
        const VkDescriptorImageInfo info = vk_picture_layers_binding(pass.pictures[p]);
        if (info.imageView == pass.bound[p]) continue;
        VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w.dstBinding = BIND_COLOR + p; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
        w.pImageInfo = &info;
        vk_frame_sets_write(r, &w, 1);
        pass.bound[p] = info.imageView;
    }
}

bool create_buffers(dai_renderer *r) {
    dai_decal_pass &pass = *r->decal_pass;
    const VkDeviceSize size = DECALS_AT + DAI_MAX_DECALS * sizeof(GpuDecal);
    for (uint32_t i = 0; i < FRAMES_IN_FLIGHT; ++i) {
        if (!vk_make_card_buffer(r, size, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &pass.buffers[i])) return false;
        const VkDescriptorBufferInfo info{ pass.buffers[i].buf, 0, VK_WHOLE_SIZE };
        VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w.dstSet = r->slots[i].dset; w.dstBinding = BIND_CELLS; w.descriptorCount = 1;
        w.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        w.pBufferInfo = &info;
        vkUpdateDescriptorSets(r->dev, 1, &w, 0, nullptr);
    }
    return true;
}

// The three pictures are sampled alike, so one of their samplers serves all.
void bind_sampler(dai_renderer *r) {
    const VkDescriptorImageInfo info = vk_picture_layers_binding(r->decal_pass->pictures[COLOR]);
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstBinding = BIND_SAMPLER; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER;
    w.pImageInfo = &info;
    vk_frame_sets_write(r, &w, 1);
}

bool create_pictures(dai_renderer *r) {
    LayerSpec spec;
    spec.largest = PICTURE_SIZE;
    spec.budget = PICTURE_BUDGET;
    spec.first_room = 1;        // a scene without decals keeps three small images
    spec.outside = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    for (int p = 0; p < PICTURES; ++p) {
        spec.format = p == COLOR ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
        r->decal_pass->pictures[p] = vk_picture_layers_create(r, spec);
        if (!r->decal_pass->pictures[p]) return false;
    }
    return true;
}

void prepare_pictures(dai_renderer *r, const std::vector<dai_decal> &decals) {
    for (int p = 0; p < PICTURES; ++p) {
        std::vector<dai_texture> wanted;
        for (const dai_decal &d : decals)
            if (const dai_texture t = picture_of(r, d, p))
                if (std::find(wanted.begin(), wanted.end(), t) == wanted.end()) wanted.push_back(t);
        vk_picture_layers_prepare(r, r->decal_pass->pictures[p], wanted);
    }
    bind_pictures(r);
}

} // namespace

bool vk_decals_init(dai_renderer *r) {
    r->decal_pass = new dai_decal_pass();
    std::fill(std::begin(r->decal_pass->stale), std::end(r->decal_pass->stale), true);
    if (!create_buffers(r) || !create_pictures(r)) return false;
    bind_sampler(r);
    bind_pictures(r);
    const OutsideFrame now(r);
    vk_decals_record(r);
    return true;
}

void vk_decals_destroy(dai_renderer *r) {
    dai_decal_pass *pass = r->decal_pass;
    if (!pass) return;
    for (PictureLayers *p : pass->pictures) vk_picture_layers_destroy(r, p);
    for (GpuBuffer &b : pass->buffers) vk_free_buffer(r, &b);
    delete pass;
    r->decal_pass = nullptr;
}

void vk_decals_prepare(dai_renderer *r) {
    dai_decal_pass &pass = *r->decal_pass;
    std::vector<dai_decal> shown;
    std::copy_if(pass.wanted.begin(), pass.wanted.end(), std::back_inserter(shown), [r](const dai_decal &d) { return usable(r, d); });
    const GpuBuffer &to = pass.buffers[r->slot];
    if (shown.empty()) {
        if (pass.stale[r->slot]) {
            std::fill(std::begin(pass.cells.buckets), std::end(pass.cells.buckets), 0u);
            vk_upload(r, to, 0, pass.cells.buckets, sizeof(pass.cells.buckets));
            pass.stale[r->slot] = false;
        }
        return;
    }
    prepare_pictures(r, shown);
    std::vector<DecalBox> boxes;
    std::vector<GpuDecal> decals;
    for (const dai_decal &d : shown) {
        // a GPU that cannot copy the picture would show a full rectangle
        if (picture_of(r, d, COLOR) && vk_picture_layers_layer(pass.pictures[COLOR], picture_of(r, d, COLOR)) < 0) continue;
        boxes.push_back(box_of(d));
        decals.push_back(packed(r, d, boxes.back()));
    }
    const uint32_t entries = vk_decal_cells_fill(boxes, &pass.cells);
    pass.stale[r->slot] = true;
    vk_upload(r, to, 0, pass.cells.buckets, sizeof(pass.cells.buckets));
    vk_upload(r, to, offsetof(DecalCells, entries), pass.cells.entries, entries * sizeof(uint32_t));
    vk_upload(r, to, DECALS_AT, decals.data(), decals.size() * sizeof(GpuDecal));
}

void vk_decals_record(dai_renderer *r) {
    for (PictureLayers *p : r->decal_pass->pictures) vk_picture_layers_record(r, p);
}

extern "C" void dai_render_decals(dai_renderer *r, const dai_decal *decals, uint32_t count) {
    if (!r) return;
    if (!decals) count = 0;
    const uint32_t dropped = count > DAI_MAX_DECALS ? count - DAI_MAX_DECALS : 0;
    r->decal_pass->wanted.assign(decals + dropped, decals + count);
}
