// One way to build a graphics pipeline. Every pass differs from the defaults in
// a handful of fields; the other eighty lines of Vulkan structs are identical.
#ifndef DAI_RHI_VULKAN_PIPELINE_HPP
#define DAI_RHI_VULKAN_PIPELINE_HPP

#include "rhi_vulkan.hpp"

#include <map>

// DepthOnly leaves the colour as it is. Filtered: a second output of the shader says how
// much of each colour stays of what is there.
enum class Blend { Opaque, Premultiplied, Sum, DepthOnly, Filtered };

struct PipelineSpec {
    const char *vert = nullptr;                 // SPIR-V file name
    const char *frag = nullptr;                 // nullptr = depth only
    bool rays = false;                          // `frag` exists for the card's ray units too: taken with SCENE_RAYS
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
    uint32_t depth_write_with = 0;              // ScenePassBits that make it write its depth after all
    VkCompareOp depth_op = VK_COMPARE_OP_LESS;
    Blend blend = Blend::Opaque;
    VkFormat color = VK_FORMAT_UNDEFINED;       // UNDEFINED = no colour attachment
    uint32_t color_count = 1;                   // attachments, all of `color` and blended alike
    uint32_t pass = 0;                          // ScenePassBits it always has
    VkFormat depth = VK_FORMAT_D32_SFLOAT;      // UNDEFINED = no depth attachment
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;      // a ScenePipeline follows the targets instead
    bool resolved = false;      // except where it draws into what the samples have become
};

bool vk_build_pipeline(dai_renderer *r, const PipelineSpec &spec, VkPipeline *out);

// A pipeline that draws into the frame's own targets, with its variants: one per
// sample count and set of ScenePassBits, each built when a pass first asks for
// it. Most programs only ever see one or two.
struct ScenePipeline {
    PipelineSpec spec;
    std::vector<VkVertexInputBindingDescription> binds;     // what spec points at
    std::vector<VkVertexInputAttributeDescription> attrs;
    uint32_t reads = 0;     // the ScenePassBits its shaders know
    std::map<uint32_t, VkPipeline> variants;
};
// Builds the plain variant at once, so a missing shader is noticed. nullptr on
// failure.
ScenePipeline *vk_create_scene_pipeline(dai_renderer *r, const PipelineSpec &spec, uint32_t reads);
// Binds the variant for r->scene_pass with `more` bits, and r->samples.
// false = it could not be built.
bool vk_bind_scene_pipeline(dai_renderer *r, ScenePipeline *pipe, uint32_t more = 0);
void vk_destroy_scene_pipeline(dai_renderer *r, ScenePipeline **pipe);

#endif
