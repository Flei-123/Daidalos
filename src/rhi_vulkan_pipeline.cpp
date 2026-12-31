#include "rhi_vulkan_pipeline.hpp"

#include <algorithm>
#include <chrono>

#include <string>

namespace {

// NAME.frag.spv or NAME.frag.units.spv, see tools/build_shaders.sh.
std::string fragment_shader(const dai_renderer *r, const PipelineSpec &s) {
    const std::string name = s.frag;
    if (!s.rays || !r->ray_units || !(s.pass & SCENE_RAYS)) return name;
    return name.substr(0, name.rfind('.')) + ".units.spv";
}

VkPipelineShaderStageCreateInfo stage_of(VkShaderStageFlagBits s, VkShaderModule m) {
    VkPipelineShaderStageCreateInfo i{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
    i.stage = s; i.module = m; i.pName = "main";
    return i;
}

VkPipelineColorBlendAttachmentState blend_of(Blend mode) {
    VkPipelineColorBlendAttachmentState b{};
    if (mode == Blend::DepthOnly) return b;
    b.colorWriteMask = 0xf;
    if (mode == Blend::Opaque) return b;
    b.blendEnable = VK_TRUE;
    b.srcColorBlendFactor = b.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    b.dstColorBlendFactor = b.dstAlphaBlendFactor = mode == Blend::Sum ? VK_BLEND_FACTOR_ONE : VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    if (mode == Blend::Filtered) {
        b.dstColorBlendFactor = VK_BLEND_FACTOR_SRC1_COLOR;
        b.dstAlphaBlendFactor = VK_BLEND_FACTOR_SRC1_ALPHA;
    }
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
    const VkPipelineColorBlendAttachmentState blend = blend_of(s.blend);
    VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    const std::vector<VkPipelineColorBlendAttachmentState> blends(s.color_count, blend);
    const std::vector<VkFormat> colors(s.color_count, s.color);
    cb.attachmentCount = has_color ? s.color_count : 0; cb.pAttachments = blends.data();
    VkPipelineRenderingCreateInfo prc{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO };
    prc.colorAttachmentCount = cb.attachmentCount; prc.pColorAttachmentFormats = colors.data();
    prc.depthAttachmentFormat = s.depth;

    VkGraphicsPipelineCreateInfo gp{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
    gp.pNext = &prc; gp.stageCount = stage_count; gp.pStages = stages;
    gp.pVertexInputState = &vi; gp.pInputAssemblyState = &ia; gp.pViewportState = &vps;
    gp.pRasterizationState = &rs; gp.pMultisampleState = &ms; gp.pDepthStencilState = &ds;
    gp.pColorBlendState = &cb; gp.pDynamicState = &dys; gp.layout = s.layout;
    return vkCreateGraphicsPipelines(r->dev, r->pipeline_cache, 1, &gp, nullptr, out);
}

} // namespace

bool vk_build_pipeline(dai_renderer *r, const PipelineSpec &s, VkPipeline *out) {
    if (r->pipeline_queue) {
        *out = VK_NULL_HANDLE;
        PipelineJob job{ s, {}, {}, out };
        if (s.bind_count) job.binds.assign(s.binds, s.binds + s.bind_count);
        if (s.attr_count) job.attrs.assign(s.attrs, s.attrs + s.attr_count);
        r->pipeline_queue->push_back(std::move(job));
        return true;
    }
    const auto start = std::chrono::high_resolution_clock::now();
    const bool built = vk_build_pipeline_now(r, s, out);
    r->pipeline_ms += std::chrono::duration<double, std::milli>(std::chrono::high_resolution_clock::now() - start).count();
    return built;
}

bool vk_build_pipeline_now(dai_renderer *r, const PipelineSpec &s, VkPipeline *out) {
    bool ok = true;
    VkShaderModule vs = load_module(r, s.vert, &ok);
    VkShaderModule fs = s.frag ? load_module(r, fragment_shader(r, s).c_str(), &ok) : VK_NULL_HANDLE;
    if (ok) {
        VkPipelineShaderStageCreateInfo stages[2] = { stage_of(VK_SHADER_STAGE_VERTEX_BIT, vs),
                                                      stage_of(VK_SHADER_STAGE_FRAGMENT_BIT, fs) };
        VkBool32 enabled[SCENE_PASS_BIT_COUNT];
        VkSpecializationMapEntry entries[SCENE_PASS_BIT_COUNT];
        for (uint32_t i = 0; i < SCENE_PASS_BIT_COUNT; ++i) {
            enabled[i] = (s.pass >> i) & 1;
            entries[i] = { i, i * (uint32_t)sizeof(VkBool32), sizeof(VkBool32) };
        }
        const VkSpecializationInfo constants{ SCENE_PASS_BIT_COUNT, entries, sizeof(enabled), enabled };
        stages[0].pSpecializationInfo = stages[1].pSpecializationInfo = &constants;
        ok = create(r, s, stages, s.frag ? 2 : 1, out) == VK_SUCCESS;
    }
    if (vs) vkDestroyShaderModule(r->dev, vs, nullptr);
    if (fs) vkDestroyShaderModule(r->dev, fs, nullptr);
    return ok;
}

static VkPipeline scene_variant(dai_renderer *r, ScenePipeline *pipe, uint32_t pass) {
    const uint32_t key = pass | (uint32_t)r->samples << SCENE_PASS_BIT_COUNT;
    const auto found = pipe->variants.find(key);
    // queued ones are null until the workers are done: do not queue them twice
    if (found != pipe->variants.end() && (found->second || r->pipeline_queue)) return found->second;
    PipelineSpec spec = pipe->spec;
    spec.pass |= pass;
    spec.depth_write |= (pass & spec.depth_write_with) != 0;
    if (!spec.resolved) spec.samples = r->samples;
    VkPipeline &slot = pipe->variants[key];
    return vk_build_pipeline(r, spec, &slot) ? slot : VK_NULL_HANDLE;
}

void vk_request_scene_variant(dai_renderer *r, ScenePipeline *pipe, uint32_t pass) { scene_variant(r, pipe, pass); }

ScenePipeline *vk_create_scene_pipeline(dai_renderer *r, const PipelineSpec &spec, uint32_t reads) {
    ScenePipeline *pipe = new ScenePipeline();
    pipe->spec = spec;
    pipe->reads = reads;
    if (spec.bind_count) pipe->binds.assign(spec.binds, spec.binds + spec.bind_count);
    if (spec.attr_count) pipe->attrs.assign(spec.attrs, spec.attrs + spec.attr_count);
    pipe->spec.binds = pipe->binds.data();
    pipe->spec.attrs = pipe->attrs.data();
    if (!r->pipeline_queue && !scene_variant(r, pipe, 0)) vk_destroy_scene_pipeline(r, &pipe);
    if (pipe) r->scene_pipelines.push_back(pipe);
    return pipe;
}

bool vk_bind_scene_pipeline(dai_renderer *r, ScenePipeline *pipe, uint32_t more) {
    const VkPipeline made = scene_variant(r, pipe, (r->scene_pass | more) & pipe->reads);
    if (!made) { r->pipeline_missing = true; return false; }
    vkCmdBindPipeline(r->cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, made);
    return true;
}

void vk_destroy_scene_pipeline(dai_renderer *r, ScenePipeline **pipe) {
    if (!*pipe) return;
    for (const auto &variant : (*pipe)->variants) vkDestroyPipeline(r->dev, variant.second, nullptr);
    r->scene_pipelines.erase(std::remove(r->scene_pipelines.begin(), r->scene_pipelines.end(), *pipe), r->scene_pipelines.end());
    delete *pipe;
    *pipe = nullptr;
}

double dai_render_pipeline_ms(const dai_renderer *r) { return r ? r->pipeline_ms : 0; }
