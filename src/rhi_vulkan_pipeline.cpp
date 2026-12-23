#include "rhi_vulkan_pipeline.hpp"

namespace {

VkPipelineShaderStageCreateInfo stage_of(VkShaderStageFlagBits s, VkShaderModule m) {
    VkPipelineShaderStageCreateInfo i{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
    i.stage = s; i.module = m; i.pName = "main";
    return i;
}

VkPipelineColorBlendAttachmentState blend_of(Blend mode) {
    VkPipelineColorBlendAttachmentState b{};
    b.colorWriteMask = 0xf;
    if (mode == Blend::Opaque) return b;
    b.blendEnable = VK_TRUE;
    b.srcColorBlendFactor = b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    b.dstColorBlendFactor = b.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    b.colorBlendOp = b.alphaBlendOp = VK_BLEND_OP_ADD;
    return b;
}

VkResult create(dai_renderer *r, const PipelineSpec &s, const VkPipelineShaderStageCreateInfo *stages,
                uint32_t stage_count, VkPipeline *out) {
    VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
    vi.vertexBindingDescriptionCount = s.bind_count; vi.pVertexBindingDescriptions = s.binds;
    vi.vertexAttributeDescriptionCount = s.attr_count; vi.pVertexAttributeDescriptions = s.attrs;
    VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia.topology = s.topology;
    VkDynamicState dyn[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dys{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    dys.dynamicStateCount = 2; dys.pDynamicStates = dyn;
    VkPipelineViewportStateCreateInfo vps{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    vps.viewportCount = 1; vps.scissorCount = 1;

    // Meshes are wound counter clockwise seen from OUTSIDE. The y flip in the
    // projection and the right handed view matrix cancel out, so outward faces
    // stay counter clockwise in framebuffer space. Getting this backwards is
    // subtle: you keep seeing the INSIDE of every object, which reads as
    // "everything is lit from the wrong side" rather than as a culling bug.
    // tests/test_render_visual.cpp [4] and [9] pin it down.
    VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = s.cull;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.depthClampEnable = s.depth_clamp ? VK_TRUE : VK_FALSE;
    rs.lineWidth = 1.0f;
    VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = s.samples;
    VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = s.depth_test ? VK_TRUE : VK_FALSE;
    ds.depthWriteEnable = s.depth_write ? VK_TRUE : VK_FALSE;
    ds.depthCompareOp = s.depth_op;

    bool has_color = s.color != VK_FORMAT_UNDEFINED;
    const uint32_t color_count = !has_color ? 0 : s.pass == ScenePass::Surface ? 2 : 1;
    const VkFormat formats[2] = { s.color, DAI_SURFACE_FORMAT };
    const VkPipelineColorBlendAttachmentState blend[2] = { blend_of(s.blend), blend_of(s.blend) };
    VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    cb.attachmentCount = color_count; cb.pAttachments = blend;
    VkPipelineRenderingCreateInfo prc{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
    prc.colorAttachmentCount = color_count; prc.pColorAttachmentFormats = formats;
    prc.depthAttachmentFormat = s.depth;

    VkGraphicsPipelineCreateInfo gp{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    gp.pNext = &prc; gp.stageCount = stage_count; gp.pStages = stages;
    gp.pVertexInputState = &vi; gp.pInputAssemblyState = &ia; gp.pViewportState = &vps;
    gp.pRasterizationState = &rs; gp.pMultisampleState = &ms; gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb; gp.pDynamicState = &dys; gp.layout = s.layout;
    return vkCreateGraphicsPipelines(r->dev, VK_NULL_HANDLE, 1, &gp, nullptr, out);
}

} // namespace

bool vk_build_pipeline(dai_renderer *r, const PipelineSpec &s, VkPipeline *out) {
    bool ok = true;
    VkShaderModule vs = load_module(r, s.vert, &ok);
    VkShaderModule fs = s.frag ? load_module(r, s.frag, &ok) : VK_NULL_HANDLE;
    if (ok) {
        VkPipelineShaderStageCreateInfo stages[2] = { stage_of(VK_SHADER_STAGE_VERTEX_BIT, vs),
                                                      stage_of(VK_SHADER_STAGE_FRAGMENT_BIT, fs) };
        // SPOT_SHADOWS and SURFACE_TARGET of the lit fragment shaders
        const VkBool32 enabled[2] = { s.pass >= ScenePass::SpotShadows, s.pass == ScenePass::Surface };
        const VkSpecializationMapEntry entries[2] = { { 0, 0, sizeof(VkBool32) },
                                                      { 1, sizeof(VkBool32), sizeof(VkBool32) } };
        const VkSpecializationInfo constants{ 2, entries, sizeof(enabled), enabled };
        stages[1].pSpecializationInfo = &constants;
        ok = create(r, s, stages, s.frag ? 2 : 1, out) == VK_SUCCESS;
    }
    if (vs) vkDestroyShaderModule(r->dev, vs, nullptr);
    if (fs) vkDestroyShaderModule(r->dev, fs, nullptr);
    return ok;
}

bool vk_build_scene_pipeline(dai_renderer *r, const PipelineSpec &spec, ScenePipeline *out) {
    PipelineSpec variant = spec;
    for (int i = 0; i < (int)ScenePass::Count; ++i) {
        variant.pass = (ScenePass)i;
        if (!vk_build_pipeline(r, variant, &out->variant[i])) return false;
    }
    return true;
}

void vk_bind_scene_pipeline(dai_renderer *r, const ScenePipeline &pipe) {
    vkCmdBindPipeline(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe.variant[(int)r->scene_pass]);
}

void vk_destroy_scene_pipeline(dai_renderer *r, ScenePipeline *pipe) {
    for (VkPipeline &p : pipe->variant) {
        if (p) vkDestroyPipeline(r->dev, p, nullptr);
        p = VK_NULL_HANDLE;
    }
}
