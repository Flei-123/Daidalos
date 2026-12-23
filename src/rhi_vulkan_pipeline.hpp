// One way to build a graphics pipeline. Every pass differs from the defaults in
// a handful of fields; the other eighty lines of Vulkan structs are identical.
#ifndef DAI_RHI_VULKAN_PIPELINE_HPP
#define DAI_RHI_VULKAN_PIPELINE_HPP

#include "rhi_vulkan.hpp"

enum class Blend { Opaque, Premultiplied };

struct PipelineSpec {
    const char *vert = nullptr;                 // SPIR-V file name
    const char *frag = nullptr;                 // nullptr = depth only
    VkPipelineLayout layout = VK_NULL_HANDLE;
    const VkVertexInputBindingDescription *binds = nullptr;
    uint32_t bind_count = 0;
    const VkVertexInputAttributeDescription *attrs = nullptr;
    uint32_t attr_count = 0;
    VkPrimitiveTopology topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkCullModeFlags cull = VK_CULL_MODE_NONE;
    bool depth_clamp = false;
    bool depth_test = true;
    bool depth_write = true;
    VkCompareOp depth_op = VK_COMPARE_OP_LESS;
    Blend blend = Blend::Opaque;
    VkFormat color = VK_FORMAT_UNDEFINED;       // UNDEFINED = no colour attachment
    VkFormat depth = VK_FORMAT_D32_SFLOAT;      // UNDEFINED = no depth attachment
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
};

bool vk_build_pipeline(dai_renderer *r, const PipelineSpec &spec, VkPipeline *out);

#endif
