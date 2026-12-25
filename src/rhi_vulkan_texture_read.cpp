// A material's colour map back in memory, for what is made out of a model while
// it loads. A blit does the unpacking of compressed blocks and the shrinking.

#include "rhi_vulkan_image.hpp"

#include "dai_baked_light.h"

#include <algorithm>

namespace {

void shrink(VkCommandBuffer cb, const TextureEntry &from, const Image &to, int32_t size) {
    uint32_t level = 0;
    while (level + 1 < from.mips && std::max(from.width, from.height) >> (level + 1) >= (uint32_t)size) ++level;
    VkImageBlit blit{};
    blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, level, 0, 1 };
    blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    blit.srcOffsets[1] = { (int32_t)std::max(1u, from.width >> level), (int32_t)std::max(1u, from.height >> level), 1 };
    blit.dstOffsets[1] = { size, size, 1 };
    vkCmdBlitImage(cb, from.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, to.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   1, &blit, VK_FILTER_LINEAR);
}

void copy_out(dai_renderer *r, const TextureEntry &texture, const Image &small, uint32_t size, const GpuBuffer &out) {
    OutsideFrame now(r);
    vk_image_transition(r->cmd, texture.image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    vk_image_transition(r->cmd, small.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
    shrink(r->cmd, texture, small, (int32_t)size);
    vk_image_transition(r->cmd, texture.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
    vk_image_transition(r->cmd, small.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = { size, size, 1 };
    vkCmdCopyImageToBuffer(r->cmd, small.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, out.buf, 1, &region);
}

} // namespace

extern "C" dai_result dai_render_material_picture(dai_renderer *r, dai_material m, uint32_t size, uint8_t *rgba) {
    if (!r || !rgba || !size) return DAI_ERR_INVALID_ARG;
    if (m >= r->materials.size()) return DAI_ERR_NOT_FOUND;
    const MaterialEntry &material = r->materials[m];
    const dai_texture map = material.tex[MAP_BASE_COLOR];
    const bool projected = material.p.tri[0] > 0.5f;
    if (!map || map >= r->textures.size() || projected || !vk_can_shrink(r, r->textures[map])) return DAI_ERR_NOT_FOUND;

    ImageSpec spec;
    spec.format = VK_FORMAT_R8G8B8A8_SRGB;
    spec.width = spec.height = size;
    spec.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    Image small;
    GpuBuffer out;
    const size_t bytes = (size_t)size * size * 4;
    const bool made = vk_image_create(r, spec, &small) &&
                      vk_make_mapped_buffer(r, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT, &out);
    if (made) {
        copy_out(r, r->textures[map], small, size, out);
        std::memcpy(rgba, out.mapped, bytes);
    }
    vk_free_buffer(r, &out);
    vk_image_destroy(r, &small);
    return made ? DAI_OK : DAI_ERR_OUT_OF_MEMORY;
}
