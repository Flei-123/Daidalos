#include "rhi_vulkan_picture_layers.hpp"

#include <algorithm>

struct PictureLayers {
    LayerSpec spec;
    struct Layer {
        dai_texture texture = 0;
        uint32_t version = 0;       // of the content that was copied
    };
    Image image;
    VkSampler sampler = VK_NULL_HANDLE;
    uint32_t size = 0, mips = 0, capacity = 0;
    std::vector<Layer> layers;
    bool blank = true;              // nothing has been copied yet
};

namespace {

const uint32_t SMALLEST = 128;

uint32_t mips_of(uint32_t size) { uint32_t n = 1; while (size >>= 1) ++n; return n; }

uint32_t size_for(const LayerSpec &spec, uint32_t layers) {
    uint32_t size = spec.largest;
    while (size > SMALLEST && (uint64_t)size * size * 4 * 4 / 3 * layers > spec.budget) size /= 2;
    return size;
}

uint32_t room_for(const LayerSpec &spec, size_t layers) {
    uint32_t room = spec.first_room;
    while (room < layers) room *= 2;
    return room;
}

bool make_room(dai_renderer *r, PictureLayers *p, uint32_t layers) {
    ImageSpec spec;
    spec.type = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    spec.format = p->spec.format;
    spec.width = spec.height = size_for(p->spec, layers);
    spec.mips = mips_of(spec.width);
    spec.layers = layers;
    Image image;
    if (!vk_image_create(r, spec, &image)) return false;
    vk_frames_wait(r);
    vk_image_destroy(r, &p->image);
    p->image = image;
    p->size = spec.width;
    p->mips = spec.mips;
    p->capacity = layers;
    p->blank = true;
    for (PictureLayers::Layer &l : p->layers) l.version = 0;
    return true;
}

void barrier(VkCommandBuffer cb, VkImage image, VkImageLayout from, VkImageLayout to, bool before_copy) {
    VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    b.srcStageMask = before_copy ? VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT : VK_PIPELINE_STAGE_2_BLIT_BIT;
    b.dstStageMask = before_copy ? VK_PIPELINE_STAGE_2_BLIT_BIT : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    b.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    b.dstAccessMask = before_copy ? VK_ACCESS_2_TRANSFER_READ_BIT | VK_ACCESS_2_TRANSFER_WRITE_BIT
                                  : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    b.oldLayout = from; b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.imageMemoryBarrierCount = 1; d.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cb, &d);
}

// Every level from the level of the original that is just large enough for it.
void copy_layer(dai_renderer *r, const PictureLayers &p, const TextureEntry &t, uint32_t layer) {
    std::vector<VkImageBlit> blits(p.mips);
    for (uint32_t m = 0; m < p.mips; ++m) {
        const uint32_t size = std::max(1u, p.size >> m);
        uint32_t from = 0;
        while (from + 1 < t.mips && std::max(t.width, t.height) >> (from + 1) >= size) ++from;
        VkImageBlit &b = blits[m];
        b = {};
        b.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, from, 0, 1 };
        b.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, layer, 1 };
        b.srcOffsets[1] = { (int32_t)std::max(1u, t.width >> from), (int32_t)std::max(1u, t.height >> from), 1 };
        b.dstOffsets[1] = { (int32_t)size, (int32_t)size, 1 };
    }
    barrier(r->cmd, t.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, true);
    vkCmdBlitImage(r->cmd, t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, p.image.image, VK_IMAGE_LAYOUT_GENERAL,
                   p.mips, blits.data(), VK_FILTER_LINEAR);
    barrier(r->cmd, t.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, false);
}

} // namespace

PictureLayers *vk_picture_layers_create(dai_renderer *r, const LayerSpec &spec) {
    PictureLayers *p = new PictureLayers();
    p->spec = spec;
    VkSamplerCreateInfo s{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    s.magFilter = s.minFilter = VK_FILTER_LINEAR;
    s.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    s.maxLod = VK_LOD_CLAMP_NONE;
    s.addressModeU = s.addressModeV = spec.outside;
    if (vkCreateSampler(r->dev, &s, nullptr, &p->sampler) == VK_SUCCESS && make_room(r, p, spec.first_room)) return p;
    vk_picture_layers_destroy(r, p);
    return nullptr;
}

void vk_picture_layers_destroy(dai_renderer *r, PictureLayers *p) {
    if (!p) return;
    vk_image_destroy(r, &p->image);
    if (p->sampler) vkDestroySampler(r->dev, p->sampler, nullptr);
    delete p;
}

void vk_picture_layers_prepare(dai_renderer *r, PictureLayers *p, std::vector<dai_texture> wanted) {
    wanted.erase(std::remove_if(wanted.begin(), wanted.end(),
                                [&](dai_texture t) { return !vk_can_shrink(r, r->textures[t]); }), wanted.end());
    // Copies are small where they are many. What a reflection shows must not depend on
    // what was drawn before (a film may start anywhere), so with fewer they grow again.
    const uint32_t enough = room_for(p->spec, wanted.size());
    if (size_for(p->spec, enough) > p->size) {
        p->layers.clear();
        make_room(r, p, enough);
    }
    const auto wants = [&](dai_texture t) { return std::find(wanted.begin(), wanted.end(), t) != wanted.end(); };
    for (PictureLayers::Layer &l : p->layers)
        if (l.texture && !wants(l.texture)) l = {};
    for (dai_texture t : wanted) {
        if (vk_picture_layers_layer(p, t) >= 0) continue;
        const auto free = std::find_if(p->layers.begin(), p->layers.end(),
                                       [](const PictureLayers::Layer &l) { return !l.texture; });
        if (free != p->layers.end()) *free = { t, 0 };
        else p->layers.push_back({ t, 0 });
    }
    const uint32_t room = room_for(p->spec, p->layers.size());
    // without the memory what does not fit is shown in its average colour
    if (room > p->capacity && !make_room(r, p, room)) p->layers.resize(p->capacity);
}

void vk_picture_layers_record(dai_renderer *r, PictureLayers *p) {
    const auto stale = [&](const PictureLayers::Layer &l) {
        return l.texture && l.version != r->textures[l.texture].version;
    };
    // Nobody prepares while nothing wears a picture, and meanwhile a scene that is left takes its textures along.
    for (PictureLayers::Layer &l : p->layers)
        if (stale(l) && !vk_can_shrink(r, r->textures[l.texture])) l = {};
    if (!p->blank && std::none_of(p->layers.begin(), p->layers.end(), stale)) return;
    barrier(r->cmd, p->image.image, p->blank ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL,
            VK_IMAGE_LAYOUT_GENERAL, true);
    for (uint32_t i = 0; i < p->layers.size(); ++i) {
        if (!stale(p->layers[i])) continue;
        const TextureEntry &t = r->textures[p->layers[i].texture];
        copy_layer(r, *p, t, i);
        p->layers[i].version = t.version;
    }
    barrier(r->cmd, p->image.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, false);
    p->blank = false;
}

float vk_picture_layers_layer(const PictureLayers *p, dai_texture texture) {
    for (size_t i = 0; i < p->layers.size(); ++i)
        if (texture && p->layers[i].texture == texture) return (float)i;
    return -1.0f;
}

VkDescriptorImageInfo vk_picture_layers_binding(const PictureLayers *p) {
    return { p->sampler, p->image.view, VK_IMAGE_LAYOUT_GENERAL };
}
