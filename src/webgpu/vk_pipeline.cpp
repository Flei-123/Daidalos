// Shader modules and graphics pipelines. The "SPIR-V" the web build embeds is the WGSL
// text translated from it, so the renderer loads it the way it always does.
#include "objects.hpp"
#include "pipelines_web.hpp"

#include <algorithm>

using namespace daiweb;

namespace {

uint32_t pending = 0;       // pipelines the browser is still compiling

// Pipelines that declare the same share one layout, so a descriptor set needs one bind group for them.
WGPUBindGroupLayout layout_for(const std::vector<Declared> &entries, const std::vector<WGPUShaderStage> &seen_by,
                               const std::vector<bool> &dynamic) {
    static std::map<std::string, WGPUBindGroupLayout> made;
    std::string key;
    std::vector<WGPUBindGroupLayoutEntry> out;
    for (size_t i = 0; i < entries.size(); ++i) {
        const Declared &d = entries[i];
        WGPUBindGroupLayoutEntry e = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
        e.binding = d.binding;
        e.visibility = seen_by[i];
        if (d.kind == Kind::Uniform || d.kind == Kind::Storage) {
            e.buffer.type = d.kind == Kind::Uniform ? WGPUBufferBindingType_Uniform : WGPUBufferBindingType_ReadOnlyStorage;
            e.buffer.hasDynamicOffset = dynamic[i];
        } else if (d.kind == Kind::Texture) {
            e.texture.sampleType = d.sample;
            e.texture.viewDimension = d.dimension;
            e.texture.multisampled = d.multisampled;
        } else {
            e.sampler.type = d.kind == Kind::Comparison ? WGPUSamplerBindingType_Comparison
                           : d.unfiltered ? WGPUSamplerBindingType_NonFiltering : WGPUSamplerBindingType_Filtering;
        }
        out.push_back(e);
        for (uint32_t v : { d.binding, (uint32_t)d.kind, (uint32_t)d.dimension, (uint32_t)d.sample, (uint32_t)seen_by[i],
                            (uint32_t)d.unfiltered, (uint32_t)d.multisampled, (uint32_t)dynamic[i] })
            key += std::to_string(v) + ',';
    }
    const auto found = made.find(key);
    if (found != made.end()) return found->second;
    WGPUBindGroupLayoutDescriptor l = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    l.entryCount = out.size();
    l.entries = out.data();
    return made[key] = wgpuDeviceCreateBindGroupLayout(context().device, &l);
}

bool is_dynamic(const PipelineLayout &layout, const Declared &d) {
    if (d.group == PUSH_GROUP && d.binding == PUSH_BINDING) return true;
    if (d.kind != Kind::Uniform || d.group >= layout.sets.size() || !layout.sets[d.group]) return false;
    const VkDescriptorSetLayoutBinding *b = layout.sets[d.group]->find(d.binding / ARRAY_ROOM);
    return b && b->descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
}

void shape_groups(const PipelineLayout &layout, const ShaderModule *vertex, const ShaderModule *fragment, Pipeline *p) {
    std::map<std::pair<uint32_t, uint32_t>, std::pair<Declared, WGPUShaderStage>> all;
    const ShaderModule *const modules[2] = { vertex, fragment };
    const WGPUShaderStage stages[2] = { WGPUShaderStage_Vertex, WGPUShaderStage_Fragment };
    for (int i = 0; i < 2; ++i) {
        if (!modules[i]) continue;
        for (const Declared &d : modules[i]->reflection.declared) {
            auto &slot = all[{ d.group, d.binding }];
            slot.first = d;
            slot.second |= stages[i];
        }
        const auto &shared = modules[i]->reflection.shared;
        p->shared.insert(p->shared.end(), shared.begin(), shared.end());
    }
    for (uint32_t group = 0; group < GROUPS; ++group) {
        std::vector<WGPUShaderStage> seen_by;
        std::vector<bool> dynamic;
        for (const auto &entry : all) {
            if (entry.first.first != group) continue;
            p->groups[group].entries.push_back(entry.second.first);
            seen_by.push_back(entry.second.second);
            dynamic.push_back(is_dynamic(layout, entry.second.first));
        }
        p->groups[group].layout = layout_for(p->groups[group].entries, seen_by, dynamic);
    }
}

// The specialization values of those constants the module kept.
std::vector<WGPUConstantEntry> constants_of(const ShaderModule &m, const VkSpecializationInfo *info,
                                            std::vector<std::string> *names) {
    std::vector<WGPUConstantEntry> out;
    if (!info) return out;
    names->reserve(info->mapEntryCount);
    for (uint32_t i = 0; i < info->mapEntryCount; ++i) {
        const VkSpecializationMapEntry &e = info->pMapEntries[i];
        const auto &kept = m.reflection.constants;
        if (std::find(kept.begin(), kept.end(), e.constantID) == kept.end()) continue;
        VkBool32 value = 0;
        std::memcpy(&value, (const char *)info->pData + e.offset, std::min<size_t>(e.size, sizeof(value)));
        names->push_back(std::to_string(e.constantID));
        WGPUConstantEntry c = WGPU_CONSTANT_ENTRY_INIT;
        c.key = text(names->back().c_str());
        c.value = value;
        out.push_back(c);
    }
    return out;
}

WGPUBlendFactor factor_of(VkBlendFactor f) {
    switch (f) {
        case VK_BLEND_FACTOR_ZERO: return WGPUBlendFactor_Zero;
        case VK_BLEND_FACTOR_ONE: return WGPUBlendFactor_One;
        case VK_BLEND_FACTOR_SRC_COLOR: return WGPUBlendFactor_Src;
        case VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR: return WGPUBlendFactor_OneMinusSrc;
        case VK_BLEND_FACTOR_SRC_ALPHA: return WGPUBlendFactor_SrcAlpha;
        case VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA: return WGPUBlendFactor_OneMinusSrcAlpha;
        case VK_BLEND_FACTOR_DST_COLOR: return WGPUBlendFactor_Dst;
        case VK_BLEND_FACTOR_DST_ALPHA: return WGPUBlendFactor_DstAlpha;
        case VK_BLEND_FACTOR_SRC1_COLOR: return WGPUBlendFactor_Src1;
        case VK_BLEND_FACTOR_SRC1_ALPHA: return WGPUBlendFactor_Src1Alpha;
        default: report("an unknown blend factor", std::to_string((int)f)); return WGPUBlendFactor_One;
    }
}

WGPUBlendOperation operation_of(VkBlendOp op) {
    switch (op) {
        case VK_BLEND_OP_SUBTRACT: return WGPUBlendOperation_Subtract;
        case VK_BLEND_OP_REVERSE_SUBTRACT: return WGPUBlendOperation_ReverseSubtract;
        case VK_BLEND_OP_MIN: return WGPUBlendOperation_Min;
        case VK_BLEND_OP_MAX: return WGPUBlendOperation_Max;
        default: return WGPUBlendOperation_Add;
    }
}

struct Targets {
    std::vector<WGPUColorTargetState> states;
    std::vector<WGPUBlendState> blends;
};

void color_targets(const VkGraphicsPipelineCreateInfo &info, const VkPipelineRenderingCreateInfo &rendering, Targets *out) {
    out->blends.resize(rendering.colorAttachmentCount);
    for (uint32_t i = 0; i < rendering.colorAttachmentCount; ++i) {
        const VkPipelineColorBlendAttachmentState &b = info.pColorBlendState->pAttachments[i];
        WGPUColorTargetState t = WGPU_COLOR_TARGET_STATE_INIT;
        const Format *f = format_of(rendering.pColorAttachmentFormats[i]);
        t.format = f ? f->texture : WGPUTextureFormat_Undefined;
        t.writeMask = b.colorWriteMask;     // Vulkan and WebGPU number the channels alike
        if (b.blendEnable) {
            out->blends[i].color = { operation_of(b.colorBlendOp), factor_of(b.srcColorBlendFactor), factor_of(b.dstColorBlendFactor) };
            out->blends[i].alpha = { operation_of(b.alphaBlendOp), factor_of(b.srcAlphaBlendFactor), factor_of(b.dstAlphaBlendFactor) };
            t.blend = &out->blends[i];
        }
        out->states.push_back(t);
    }
}

// Vulkan lets a pipeline without fragment shader draw into a pass with colour, WebGPU wants
// the targets named, and only a fragment stage can name them.
WGPUShaderModule silent_fragment() {
    static WGPUShaderModule module = nullptr;
    if (module) return module;
    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code = text("@fragment fn main() {}");
    WGPUShaderModuleDescriptor d = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    d.nextInChain = &source.chain;
    return module = wgpuDeviceCreateShaderModule(context().device, &d);
}

struct VertexInput {
    std::vector<WGPUVertexBufferLayout> buffers;
    std::vector<std::vector<WGPUVertexAttribute>> attributes;
};

void vertex_input(const VkPipelineVertexInputStateCreateInfo &vi, VertexInput *out) {
    out->buffers.assign(vi.vertexBindingDescriptionCount, WGPU_VERTEX_BUFFER_LAYOUT_INIT);
    out->attributes.resize(vi.vertexBindingDescriptionCount);
    for (uint32_t i = 0; i < vi.vertexAttributeDescriptionCount; ++i) {
        const VkVertexInputAttributeDescription &a = vi.pVertexAttributeDescriptions[i];
        const Format *f = format_of(a.format);
        WGPUVertexAttribute attribute = WGPU_VERTEX_ATTRIBUTE_INIT;
        attribute.format = f ? f->vertex : WGPUVertexFormat_Float32;
        attribute.offset = a.offset;
        attribute.shaderLocation = a.location;
        out->attributes[a.binding].push_back(attribute);
    }
    for (uint32_t i = 0; i < vi.vertexBindingDescriptionCount; ++i) {
        const VkVertexInputBindingDescription &b = vi.pVertexBindingDescriptions[i];
        WGPUVertexBufferLayout &l = out->buffers[b.binding];
        l.arrayStride = b.stride;
        l.stepMode = b.inputRate == VK_VERTEX_INPUT_RATE_INSTANCE ? WGPUVertexStepMode_Instance : WGPUVertexStepMode_Vertex;
        l.attributeCount = out->attributes[b.binding].size();
        l.attributes = out->attributes[b.binding].data();
    }
}

WGPUPrimitiveState primitive_of(const VkGraphicsPipelineCreateInfo &info) {
    WGPUPrimitiveState p = WGPU_PRIMITIVE_STATE_INIT;
    switch (info.pInputAssemblyState->topology) {
        case VK_PRIMITIVE_TOPOLOGY_POINT_LIST: p.topology = WGPUPrimitiveTopology_PointList; break;
        case VK_PRIMITIVE_TOPOLOGY_LINE_LIST: p.topology = WGPUPrimitiveTopology_LineList; break;
        case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP: p.topology = WGPUPrimitiveTopology_LineStrip; break;
        case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP: p.topology = WGPUPrimitiveTopology_TriangleStrip; break;
        default: p.topology = WGPUPrimitiveTopology_TriangleList; break;
    }
    const VkPipelineRasterizationStateCreateInfo &rs = *info.pRasterizationState;
    p.cullMode = rs.cullMode == VK_CULL_MODE_BACK_BIT ? WGPUCullMode_Back
               : rs.cullMode == VK_CULL_MODE_FRONT_BIT ? WGPUCullMode_Front : WGPUCullMode_None;
    p.frontFace = rs.frontFace == VK_FRONT_FACE_CLOCKWISE ? WGPUFrontFace_CW : WGPUFrontFace_CCW;
    p.unclippedDepth = rs.depthClampEnable && has_feature(WGPUFeatureName_DepthClipControl);
    return p;
}

// Compiled beside the program: the browser builds many at once, and none of them holds up the page.
void pipeline_arrived(WGPUCreatePipelineAsyncStatus status, WGPURenderPipeline made, WGPUStringView message, void *into,
                      void *) {
    Pipeline *p = static_cast<Pipeline *>(into);
    p->waiting = false;
    --pending;
    if (status == WGPUCreatePipelineAsyncStatus_Success) p->pipeline = made;
    else report("a pipeline was refused", text_of(message));
}

void create_beside(const WGPURenderPipelineDescriptor &d, Pipeline *p) {
    WGPUCreateRenderPipelineAsyncCallbackInfo answer = WGPU_CREATE_RENDER_PIPELINE_ASYNC_CALLBACK_INFO_INIT;
    answer.mode = WGPUCallbackMode_AllowSpontaneous;
    answer.callback = pipeline_arrived;
    answer.userdata1 = p;
    p->waiting = true;
    ++pending;
    p->future = wgpuDeviceCreateRenderPipelineAsync(context().device, &d, answer);
}

const VkPipelineRenderingCreateInfo *rendering_of(const VkGraphicsPipelineCreateInfo &info) {
    for (auto *next = static_cast<const VkBaseInStructure *>(info.pNext); next; next = next->pNext)
        if (next->sType == VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO)
            return reinterpret_cast<const VkPipelineRenderingCreateInfo *>(next);
    return nullptr;
}

Pipeline *build(const VkGraphicsPipelineCreateInfo &info) {
    const VkPipelineRenderingCreateInfo *rendering = rendering_of(info);
    const PipelineLayout &layout = *object<PipelineLayout>(info.layout);
    const ShaderModule *vs = nullptr, *fs = nullptr;
    const VkSpecializationInfo *vc = nullptr, *fc = nullptr;
    for (uint32_t i = 0; i < info.stageCount; ++i) {
        const bool vertex = info.pStages[i].stage == VK_SHADER_STAGE_VERTEX_BIT;
        (vertex ? vs : fs) = object<ShaderModule>(info.pStages[i].module);
        (vertex ? vc : fc) = info.pStages[i].pSpecializationInfo;
    }
    Pipeline *p = new Pipeline();
    shape_groups(layout, vs, fs, p);
    WGPUBindGroupLayout groups[GROUPS];
    for (uint32_t i = 0; i < GROUPS; ++i) groups[i] = p->groups[i].layout;
    WGPUPipelineLayoutDescriptor pl = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pl.bindGroupLayoutCount = GROUPS;
    pl.bindGroupLayouts = groups;

    std::vector<std::string> vertex_names, fragment_names;
    const auto vertex_constants = constants_of(*vs, vc, &vertex_names);
    VertexInput input;
    vertex_input(*info.pVertexInputState, &input);
    WGPURenderPipelineDescriptor d = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    d.layout = wgpuDeviceCreatePipelineLayout(context().device, &pl);
    d.vertex.module = vs->module;
    d.vertex.entryPoint = text("main");
    d.vertex.constantCount = vertex_constants.size();
    d.vertex.constants = vertex_constants.data();
    d.vertex.bufferCount = input.buffers.size();
    d.vertex.buffers = input.buffers.data();
    d.primitive = primitive_of(info);
    d.multisample.count = (uint32_t)info.pMultisampleState->rasterizationSamples;

    WGPUDepthStencilState depth = WGPU_DEPTH_STENCIL_STATE_INIT;
    if (rendering->depthAttachmentFormat != VK_FORMAT_UNDEFINED) {
        const VkPipelineDepthStencilStateCreateInfo &ds = *info.pDepthStencilState;
        depth.format = format_of(rendering->depthAttachmentFormat)->texture;
        const bool writes = ds.depthTestEnable && ds.depthWriteEnable;
        depth.depthWriteEnabled = writes ? WGPUOptionalBool_True : WGPUOptionalBool_False;
        depth.depthCompare = ds.depthTestEnable ? compare_of(ds.depthCompareOp) : WGPUCompareFunction_Always;
        d.depthStencil = &depth;
    }

    Targets targets;
    color_targets(info, *rendering, &targets);
    std::vector<WGPUConstantEntry> fragment_constants;
    WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
    if (fs || !targets.states.empty()) {
        if (fs) fragment_constants = constants_of(*fs, fc, &fragment_names);
        fragment.module = fs ? fs->module : silent_fragment();
        fragment.entryPoint = text("main");
        fragment.constantCount = fragment_constants.size();
        fragment.constants = fragment_constants.data();
        fragment.targetCount = targets.states.size();
        fragment.targets = targets.states.data();
        d.fragment = &fragment;
    }
    create_beside(d, p);
    wgpuPipelineLayoutRelease(d.layout);
    return p;
}

} // namespace

namespace daiweb {

void finish_pipeline(Pipeline *p) {
    if (p->waiting) wait(p->future);
}

uint32_t pipelines_pending() { return pending; }

} // namespace daiweb

VKAPI_ATTR VkResult VKAPI_CALL vkCreateShaderModule(VkDevice, const VkShaderModuleCreateInfo *info,
                                                    const VkAllocationCallbacks *, VkShaderModule *out) {
    const char *code = reinterpret_cast<const char *>(info->pCode);
    const std::string wgsl(code, strnlen(code, info->codeSize));    // padded with zeros to whole words
    ShaderModule *m = new ShaderModule();
    m->reflection = reflect(wgsl);
    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code = { wgsl.data(), wgsl.size() };
    WGPUShaderModuleDescriptor d = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    d.nextInChain = &source.chain;
    m->module = wgpuDeviceCreateShaderModule(context().device, &d);
    *out = handle<VkShaderModule>(m);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyShaderModule(VkDevice, VkShaderModule module, const VkAllocationCallbacks *) {
    ShaderModule *m = object<ShaderModule>(module);
    if (!m) return;
    wgpuShaderModuleRelease(m->module);
    delete m;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreatePipelineLayout(VkDevice, const VkPipelineLayoutCreateInfo *info,
                                                      const VkAllocationCallbacks *, VkPipelineLayout *out) {
    PipelineLayout *l = new PipelineLayout();
    for (uint32_t i = 0; i < info->setLayoutCount; ++i)
        l->sets.push_back(object<DescriptorSetLayout>(info->pSetLayouts[i]));
    for (uint32_t i = 0; i < info->pushConstantRangeCount; ++i)
        l->push_size = std::max(l->push_size, info->pPushConstantRanges[i].offset + info->pPushConstantRanges[i].size);
    *out = handle<VkPipelineLayout>(l);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyPipelineLayout(VkDevice, VkPipelineLayout layout, const VkAllocationCallbacks *) {
    delete object<PipelineLayout>(layout);
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateGraphicsPipelines(VkDevice, VkPipelineCache, uint32_t count,
                                                         const VkGraphicsPipelineCreateInfo *infos,
                                                         const VkAllocationCallbacks *, VkPipeline *out) {
    VkResult result = VK_SUCCESS;
    for (uint32_t i = 0; i < count; ++i) {
        Pipeline *p = build(infos[i]);
        out[i] = handle<VkPipeline>(p);
        if (!p) result = VK_ERROR_UNKNOWN;
    }
    return result;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyPipeline(VkDevice, VkPipeline pipeline, const VkAllocationCallbacks *) {
    Pipeline *p = object<Pipeline>(pipeline);
    if (!p) return;
    daiweb::finish_pipeline(p);        // its callback still writes into it
    if (p->pipeline) wgpuRenderPipelineRelease(p->pipeline);
    delete p;
}

// The browser keeps compiled shaders itself.
VKAPI_ATTR VkResult VKAPI_CALL vkCreatePipelineCache(VkDevice, const VkPipelineCacheCreateInfo *, const VkAllocationCallbacks *,
                                                     VkPipelineCache *out) {
    *out = VK_NULL_HANDLE;
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyPipelineCache(VkDevice, VkPipelineCache, const VkAllocationCallbacks *) {}

VKAPI_ATTR VkResult VKAPI_CALL vkGetPipelineCacheData(VkDevice, VkPipelineCache, size_t *size, void *) {
    *size = 0;
    return VK_SUCCESS;
}
