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
    ScenePass pass = ScenePass::Plain;          // Surface adds an attachment with the same blending
    VkFormat depth = VK_FORMAT_D32_SFLOAT;      // UNDEFINED = no depth attachment
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
};

bool vk_build_pipeline(dai_renderer *r, const PipelineSpec &spec, VkPipeline *out);

// All variants of a pipeline of the scene pass, and the one that fits the pass
// being recorded.
#define DAI_SURFACE_FORMAT VK_FORMAT_R8G8B8A8_UNORM
bool vk_build_scene_pipeline(dai_renderer *r, const PipelineSpec &spec, ScenePipeline *out);
void vk_bind_scene_pipeline(dai_renderer *r, const ScenePipeline &pipe);
void vk_destroy_scene_pipeline(dai_renderer *r, ScenePipeline *pipe);

#endif
