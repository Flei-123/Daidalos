// The graphics card can give up on a frame: a driver resets it after a fault, and
// from then on every call fails. The host is told so once, in words.
//
// DAI_GPU_TRACE=1 leaves a mark behind every pass where the driver can keep them
// (NVIDIA), so the message also names the pass that was the last to finish.

#include "rhi_vulkan.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

const char *reached(dai_renderer *r, VkPipelineStageFlagBits stage) {
    const auto ask = (PFN_vkGetQueueCheckpointDataNV)vkGetDeviceProcAddr(r->dev, "vkGetQueueCheckpointDataNV");
    if (!ask) return "nothing";
    uint32_t count = 0;
    ask(r->queue, &count, nullptr);
    std::vector<VkCheckpointDataNV> marks(count, { VK_STRUCTURE_TYPE_CHECKPOINT_DATA_NV });
    ask(r->queue, &count, marks.data());
    for (const VkCheckpointDataNV &m : marks)
        if (m.stage == stage && m.pCheckpointMarker) return (const char *)m.pCheckpointMarker;
    return "nothing";
}

} // namespace

const char *vk_trace_extension(const std::vector<VkExtensionProperties> &offered) {
    if (!std::getenv("DAI_GPU_TRACE")) return nullptr;
    for (const VkExtensionProperties &e : offered)
        if (!std::strcmp(e.extensionName, VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME))
            return VK_NV_DEVICE_DIAGNOSTIC_CHECKPOINTS_EXTENSION_NAME;
    return nullptr;
}

void vk_trace_init(dai_renderer *r) {
    r->set_checkpoint = (PFN_vkCmdSetCheckpointNV)vkGetDeviceProcAddr(r->dev, "vkCmdSetCheckpointNV");
}

void vk_trace_mark(const dai_renderer *r, VkCommandBuffer cmd, const char *pass) {
    if (r->set_checkpoint) r->set_checkpoint(cmd, pass);
}

bool vk_accepted(dai_renderer *r, VkResult result) {
    if (result == VK_SUCCESS) return true;
    if (r->lost) return false;
    r->lost = result == VK_ERROR_DEVICE_LOST;
    if (!r->lost)
        std::snprintf(r->err, sizeof(r->err), "the graphics card refused the frame (Vulkan error %d)", (int)result);
    else if (r->set_checkpoint)
        std::snprintf(r->err, sizeof(r->err), "the graphics card stopped; last pass finished: %s, last one begun behind: %s",
                      reached(r, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT), reached(r, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT));
    else
        std::snprintf(r->err, sizeof(r->err), "the graphics card stopped (its driver was reset)");
    return false;
}

extern "C" int dai_render_lost(dai_renderer *r) { return r && r->lost ? 1 : 0; }
