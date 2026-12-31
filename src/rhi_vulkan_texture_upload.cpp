#include "rhi_vulkan_texture_upload.hpp"

#include "rhi_vulkan_image.hpp"

#include <algorithm>
#include <cstring>

namespace {

const size_t BLOCK = 16u << 20;             // one allocation for many textures
const size_t MOST_PENDING = 32u << 20;      // staging memory in use at once; the caller waits for its copy

// Where `size` bytes go. The first of a batch gets exactly its size: while a game runs, it is the only one.
StagingBlock *room_for(dai_renderer *r, size_t size) {
    TextureUploads &u = r->texture_uploads;
    if (!u.blocks.empty() && u.blocks.back().used + size <= u.blocks.back().buffer.size) return &u.blocks.back();
    StagingBlock block{};
    const size_t bytes = u.blocks.empty() ? size : std::max(size, BLOCK);
    if (!vk_make_buffer(r, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, HOST_MEMORY, &block.buffer, true)) {
        vk_free_buffer(r, &block.buffer);
        return nullptr;
    }
    u.blocks.push_back(block);
    return &u.blocks.back();
}

void record_copy(VkCommandBuffer cb, VkImage image, VkBuffer from, size_t at, const std::vector<gputex::Level> &levels) {
    std::vector<VkBufferImageCopy> regions(levels.size());
    for (uint32_t i = 0; i < (uint32_t)levels.size(); ++i) {
        regions[i].bufferOffset = at + levels[i].offset;
        regions[i].imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, i, 0, 1 };
        regions[i].imageExtent = { levels[i].w, levels[i].h, 1 };
    }
    const uint32_t mips = (uint32_t)levels.size();
    vk_mip_barrier(cb, image, 0, mips, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT);
    vkCmdCopyBufferToImage(cb, from, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, mips, regions.data());
    vk_mip_barrier(cb, image, 0, mips, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                   VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                   VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT,
                   VK_ACCESS_2_SHADER_SAMPLED_READ_BIT);
}

} // namespace

bool vk_texture_fill(dai_renderer *r, VkImage image, const void *bytes, size_t size, const std::vector<gputex::Level> &levels) {
    TextureUploads &u = r->texture_uploads;
    if (u.bytes + size > MOST_PENDING) vk_texture_uploads_finish(r);
    StagingBlock *const block = room_for(r, size);
    if (!block) return false;
    std::memcpy((uint8_t *)block->buffer.mapped + block->used, bytes, size);
    if (!u.commands) u.commands = vk_one_shot_begin(r);
    record_copy(u.commands, image, block->buffer.buf, block->used, levels);
    const size_t ALIGNED = 16;              // of a block of BC5 and BC7
    block->used += (size + ALIGNED - 1) / ALIGNED * ALIGNED;
    u.bytes += size;
    return true;
}

void vk_texture_uploads_finish(dai_renderer *r) {
    if (!r->texture_uploads.commands) return;
    TextureUploads done;
    std::swap(done, r->texture_uploads);    // the submit below asks for this again
    vk_one_shot_submit(r, done.commands);
    for (StagingBlock &block : done.blocks) vk_free_buffer(r, &block.buffer);
}
