// How long the GPU worked on a frame: two timestamps around the command buffer.

#include "rhi_vulkan.hpp"

void vk_timing_init(dai_renderer *r, uint32_t valid_bits, float ns_per_tick) {
    if (!valid_bits || ns_per_tick <= 0.0f) return;
    VkQueryPoolCreateInfo qc{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
    qc.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qc.queryCount = 2;
    if (vkCreateQueryPool(r->dev, &qc, nullptr, &r->timestamps) != VK_SUCCESS) return;
    r->timestamp_ms = (double)ns_per_tick * 1e-6;
    r->timestamp_mask = valid_bits >= 64 ? ~0ULL : (1ULL << valid_bits) - 1;
}

void vk_timing_begin(dai_renderer *r) {
    if (!r->timestamps) return;
    vkCmdResetQueryPool(r->cmd, r->timestamps, 0, 2);
    vkCmdWriteTimestamp2(r->cmd, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, r->timestamps, 0);
}

void vk_timing_end(dai_renderer *r) {
    if (r->timestamps) vkCmdWriteTimestamp2(r->cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, r->timestamps, 1);
}

void vk_timing_collect(dai_renderer *r) {
    if (!r->timestamps) return;
    uint64_t t[2] = {};
    const VkResult got = vkGetQueryPoolResults(r->dev, r->timestamps, 0, 2, sizeof(t), t, sizeof(t[0]),
                                               VK_QUERY_RESULT_64_BIT);
    // masked, so a counter that wrapped in between still gives the difference
    r->last_gpu_ms = got == VK_SUCCESS ? (double)((t[1] - t[0]) & r->timestamp_mask) * r->timestamp_ms : -1.0;
}

void vk_timing_destroy(dai_renderer *r) {
    if (r->timestamps) vkDestroyQueryPool(r->dev, r->timestamps, nullptr);
    r->timestamps = VK_NULL_HANDLE;
}
