#include "rhi_vulkan_bounce_images.hpp"

#include "rhi_vulkan_frames.hpp"

#include <vector>

namespace {

enum { BIND_PROBES = 7 };       // set 0, see shaders/include/baked_light.glsl
const VkFormat FORMAT = VK_FORMAT_R16G16B16A16_SFLOAT;
const VkPipelineStageFlags2 READERS = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

bool create_pair(dai_renderer *r, const ProbeLevel &largest, ProbeImages *p, int i) {
    ImageSpec atlas;
    atlas.format = FORMAT;
    atlas.width = largest.most[0];
    atlas.height = largest.most[1] * largest.most[2];
    atlas.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ImageSpec volume;
    volume.type = VK_IMAGE_VIEW_TYPE_3D;
    volume.format = FORMAT;
    volume.width = largest.most[0]; volume.height = largest.most[1]; volume.depth = largest.most[2];
    return vk_image_create(r, atlas, &p->atlas[i]) && vk_image_create(r, volume, &p->volume[i]);
}

void volumes_barrier(dai_renderer *r, const ProbeImages &p, bool to_copy) {
    for (const Image &v : p.volume) {
        if (to_copy)
            vk_barrier(r->cmd, v.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, READERS, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
                       VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
        else
            vk_barrier(r->cmd, v.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                       VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT,
                       VK_ACCESS_2_TRANSFER_WRITE_BIT, READERS, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
    }
}

} // namespace

bool vk_probe_images_create(dai_renderer *r, const ProbeLevel &largest, ProbeImages *out) {
    out->sampler = vk_smooth_sampler(r);
    if (!out->sampler) return false;
    for (int i = 0; i < PROBE_IMAGES; ++i)
        if (!create_pair(r, largest, out, i)) return false;
    const OutsideFrame now(r);      // every frame finds the volumes readable
    for (const Image &v : out->volume)
        vk_image_transition(r->cmd, v.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    return true;
}

void vk_probe_images_destroy(dai_renderer *r, ProbeImages *p) {
    for (int i = 0; i < PROBE_IMAGES; ++i) {
        vk_image_destroy(r, &p->atlas[i]);
        vk_image_destroy(r, &p->volume[i]);
    }
    if (p->sampler) vkDestroySampler(r->dev, p->sampler, nullptr);
    p->sampler = VK_NULL_HANDLE;
}

void vk_probe_images_bind(dai_renderer *r, const ProbeImages &p) {
    VkDescriptorImageInfo info[PROBE_IMAGES];
    for (int i = 0; i < PROBE_IMAGES; ++i)
        info[i] = { p.sampler, p.volume[i].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstBinding = BIND_PROBES; w.descriptorCount = PROBE_IMAGES;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w.pImageInfo = info;
    vk_frame_sets_write(r, &w, 1);
}

void vk_probe_atlas_to_target(dai_renderer *r, const ProbeImages &p) {
    for (const Image &a : p.atlas)
        vk_barrier(r->cmd, a.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
                   VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                   VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
}

void vk_probe_atlas_publish(dai_renderer *r, const ProbeImages &p, const ProbeGrid &grid, int first, int slices) {
    for (const Image &a : p.atlas)
        vk_barrier(r->cmd, a.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                   VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                   VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
    volumes_barrier(r, p, true);
    std::vector<VkImageCopy> regions(slices);
    for (int i = 0; i < slices; ++i) {
        VkImageCopy &c = regions[i];
        c.srcSubresource = c.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        c.srcOffset = { 0, (first + i) * grid.count[1], 0 };
        c.dstOffset = { 0, 0, first + i };
        c.extent = { (uint32_t)grid.count[0], (uint32_t)grid.count[1], 1 };
    }
    for (int i = 0; i < PROBE_IMAGES; ++i)
        vkCmdCopyImage(r->cmd, p.atlas[i].image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, p.volume[i].image,
                       VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, (uint32_t)regions.size(), regions.data());
    volumes_barrier(r, p, false);
}
