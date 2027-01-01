// The slots of the frames in flight (rhi_vulkan_frames.hpp says what keeps them
// apart).

#include "rhi_vulkan.hpp"
#include "rhi_vulkan_lamp_grid.hpp"

namespace {

const size_t kMinUpload = 64 * 1024;

bool create_pool(dai_renderer *r) {
    // per slot, as counted in the layout of set 0 (rhi_vulkan.cpp)
    const VkDescriptorPoolSize sizes[5] = { { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, FRAMES_IN_FLIGHT },
                                            { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 14 * FRAMES_IN_FLIGHT },
                                            { VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 3 * FRAMES_IN_FLIGHT },
                                            { VK_DESCRIPTOR_TYPE_SAMPLER, FRAMES_IN_FLIGHT },
                                            { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 7 * FRAMES_IN_FLIGHT } };
    VkDescriptorPoolCreateInfo ci{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    ci.maxSets = FRAMES_IN_FLIGHT; ci.poolSizeCount = 5; ci.pPoolSizes = sizes;
    return vkCreateDescriptorPool(r->dev, &ci, nullptr, &r->dpool) == VK_SUCCESS;
}

bool create_buffers(dai_renderer *r, FrameSlot *s) {
    // Several cameras in one buffer: the descriptor is DYNAMIC, so each view
    // binds its part by offset and the shader never changes.
    if (!vk_make_buffer(r, (VkDeviceSize)r->ubo_stride * DAI_UBO_SLOTS, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                        HOST_MEMORY, &s->ubo, true)) return false;
    // identity, so an unskinned draw through a skinned pipeline is harmless
    const std::vector<Mat4> rest(DAI_MAX_JOINTS, mat_identity());
    const std::vector<uint8_t> dark(sizeof(LampGrid) + DAI_MAX_LIGHTS * sizeof(GpuLight), 0);
    return vk_make_filled_buffer(r, rest.data(), rest.size() * sizeof(Mat4), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &s->joints) &&
           vk_make_filled_buffer(r, dark.data(), dark.size(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, &s->lights);
}

void write_buffers(dai_renderer *r, const FrameSlot &s) {
    const VkDescriptorBufferInfo info[3] = { { s.ubo.buf, 0, sizeof(FrameUBO) },
                                             { s.joints.buf, 0, VK_WHOLE_SIZE },
                                             { s.lights.buf, 0, VK_WHOLE_SIZE } };
    const uint32_t binding[3] = { 0, 2, 3 };
    VkWriteDescriptorSet w[3]{};
    for (uint32_t i = 0; i < 3; ++i) {
        w[i] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        w[i].dstSet = s.dset; w[i].dstBinding = binding[i]; w[i].descriptorCount = 1;
        w[i].descriptorType = i ? VK_DESCRIPTOR_TYPE_STORAGE_BUFFER : VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
        w[i].pBufferInfo = &info[i];
    }
    vkUpdateDescriptorSets(r->dev, 3, w, 0, nullptr);
}

bool create_slot(dai_renderer *r, FrameSlot *s) {
    VkCommandBufferAllocateInfo cbi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO };
    cbi.commandPool = r->pool; cbi.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cbi.commandBufferCount = 1;
    const VkFenceCreateInfo fci{ VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
    VkDescriptorSetAllocateInfo dsa{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    dsa.descriptorPool = r->dpool; dsa.descriptorSetCount = 1; dsa.pSetLayouts = &r->dsl;
    if (vkAllocateCommandBuffers(r->dev, &cbi, &s->cmd) != VK_SUCCESS ||
        vkCreateFence(r->dev, &fci, nullptr, &s->fence) != VK_SUCCESS ||
        vkAllocateDescriptorSets(r->dev, &dsa, &s->dset) != VK_SUCCESS || !create_buffers(r, s)) return false;
    vk_timing_create(r, &s->timer);
    vk_sight_create(r, &s->sight);
    write_buffers(r, *s);
    return vk_faces_create(r, s);
}

void free_retired(dai_renderer *r, FrameSlot *s) {
    for (GpuBuffer &b : s->retired) vk_free_buffer(r, &b);
    s->retired.clear();
}

void wait_for(dai_renderer *r, FrameSlot *s) {
    if (!s->in_flight) return;
    vk_accepted(r, vkWaitForFences(r->dev, 1, &s->fence, VK_TRUE, UINT64_MAX));
    s->in_flight = false;
    free_retired(r, s);
    vk_timing_collect(r, s->timer);
    vk_sight_collect(r, s->sight);
}

} // namespace

bool vk_frames_create(dai_renderer *r) {
    VkPhysicalDeviceProperties pd{};
    vkGetPhysicalDeviceProperties(r->phys, &pd);
    VkDeviceSize align = pd.limits.minUniformBufferOffsetAlignment;
    if (align < 16) align = 16;
    r->ubo_stride = (uint32_t)((sizeof(FrameUBO) + align - 1) / align * align);
    if (!create_pool(r)) return false;
    for (FrameSlot &s : r->slots)
        if (!create_slot(r, &s)) return false;
    r->frame = &r->slots[0];
    return vk_morphs_init(r);
}

void vk_frames_destroy(dai_renderer *r) {
    vk_morphs_destroy(r);
    for (FrameSlot &s : r->slots) {
        free_retired(r, &s);
        for (GpuBuffer *b : { &s.ubo, &s.joints, &s.faces, &s.lights, &s.instances, &s.terrain, &s.particles, &s.ui_verts, &s.lines, &s.staging })
            vk_free_buffer(r, b);
        vk_timing_destroy(r, &s.timer);
        vk_sight_destroy(r, &s.sight);
        if (s.fence) vkDestroyFence(r->dev, s.fence, nullptr);
    }
    if (r->dpool) vkDestroyDescriptorPool(r->dev, r->dpool, nullptr);
}

void vk_frames_wait(dai_renderer *r) {
    for (uint32_t i = 1; i <= FRAMES_IN_FLIGHT; ++i)    // oldest first, so the newest times are kept
        wait_for(r, &r->slots[(r->slot + i) % FRAMES_IN_FLIGHT]);
}

void vk_frame_next(dai_renderer *r) {
    r->slot = (r->slot + 1) % FRAMES_IN_FLIGHT;
    r->frame = &r->slots[r->slot];
    wait_for(r, r->frame);
}

void vk_frame_begin(dai_renderer *r, size_t upload_limit) {
    r->cmd = r->frame->cmd;
    vkResetCommandBuffer(r->cmd, 0);
    VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(r->cmd, &bi);

    // The frame before, or its copy to the window, may still use the same images.
    VkMemoryBarrier2 all{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    all.srcStageMask = all.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    all.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
    all.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
    VkDependencyInfo d{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    d.memoryBarrierCount = 1; d.pMemoryBarriers = &all;
    vkCmdPipelineBarrier2(r->cmd, &d);
    vk_uploads_record(r, upload_limit);
    vk_sight_begin(r);
    vk_timing_begin(r);     // behind the barrier, or the frame before would count as well
}

bool vk_frame_submit(dai_renderer *r) {
    if (!vk_accepted(r, vkEndCommandBuffer(r->cmd))) return false;
    vk_texture_uploads_finish(r);
    vkResetFences(r->dev, 1, &r->frame->fence);
    VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
    si.commandBufferCount = 1; si.pCommandBuffers = &r->cmd;
    r->frame->in_flight = vk_accepted(r, vkQueueSubmit(r->queue, 1, &si, r->frame->fence));
    return r->frame->in_flight;
}

bool vk_frame_reserve(dai_renderer *r, GpuBuffer *buffer, VkBufferUsageFlags usage, size_t bytes) {
    if (buffer->buf && buffer->size >= bytes) return true;
    size_t capacity = buffer->size ? (size_t)buffer->size : kMinUpload;
    while (capacity < bytes) capacity *= 2;
    vk_free_buffer(r, buffer);
    if (vk_make_buffer(r, capacity, usage, HOST_MEMORY, buffer, true)) return true;
    vk_free_buffer(r, buffer);
    return false;
}

bool vk_frame_upload(dai_renderer *r, GpuBuffer *buffer, VkBufferUsageFlags usage, const void *data, size_t bytes) {
    if (!bytes) return true;
    if (!vk_frame_reserve(r, buffer, usage, bytes)) return false;
    std::memcpy(buffer->mapped, data, bytes);
    return true;
}

void vk_frame_sets_write(dai_renderer *r, VkWriteDescriptorSet *writes, uint32_t count) {
    vk_frames_wait(r);
    for (const FrameSlot &s : r->slots) {
        for (uint32_t i = 0; i < count; ++i) writes[i].dstSet = s.dset;
        vkUpdateDescriptorSets(r->dev, count, writes, 0, nullptr);
    }
}
