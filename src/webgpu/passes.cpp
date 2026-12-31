// Blits, clears inside a pass and depth resolves: one command in Vulkan, a draw of
// one triangle here.
#include "commands.hpp"

using namespace daiweb;

namespace daiweb {
namespace {

const char *const TRIANGLE = R"(
struct Settings { a: vec4<f32>, b: vec4<f32> }
@group(0) @binding(0) var<uniform> settings: Settings;
@vertex fn corner(@builtin(vertex_index) i: u32) -> @builtin(position) vec4<f32> {
    let p = vec2<f32>(f32((i << 1u) & 2u), f32(i & 2u));
    return vec4<f32>(p * 2.0 - 1.0, settings.b.x, 1.0);
}
)";

// a: source rectangle in texture coordinates; b: target rectangle in pixels
const char *const BLIT = R"(
@group(0) @binding(1) var source: texture_2d<f32>;
@group(0) @binding(2) var smooth_or_not: sampler;
@fragment fn main(@builtin(position) at: vec4<f32>) -> @location(0) vec4<f32> {
    let t = (at.xy - settings.b.xy) / (settings.b.zw - settings.b.xy);
    return textureSampleLevel(source, smooth_or_not, mix(settings.a.xy, settings.a.zw, t), 0.0);
}
)";

const char *const CLEAR = R"(
@fragment fn main() -> @location(0) vec4<f32> { return settings.a; }
)";

const char *const RESOLVE = R"(
@group(0) @binding(1) var source: texture_depth_multisampled_2d;
@fragment fn main(@builtin(position) at: vec4<f32>) -> @builtin(frag_depth) f32 {
    return textureLoad(source, vec2<i32>(at.xy), 0);
}
)";

enum class Job { Blit, Clear, Resolve };

struct Recipe {
    Job job;
    WGPUTextureFormat color, depth;
    uint32_t samples;
    bool writes_color;
};

WGPUShaderModule module_of(const char *fragment) {
    static std::map<const char *, WGPUShaderModule> made;
    WGPUShaderModule &m = made[fragment];
    if (m) return m;
    const std::string code = std::string(TRIANGLE) + fragment;
    WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
    source.code = { code.data(), code.size() };
    WGPUShaderModuleDescriptor d = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    d.nextInChain = &source.chain;
    return m = wgpuDeviceCreateShaderModule(context().device, &d);
}

WGPURenderPipeline pipeline_of(const Recipe &r) {
    static std::map<uint64_t, WGPURenderPipeline> made;
    const uint64_t key = (uint64_t)r.job | (uint64_t)r.color << 8 | (uint64_t)r.depth << 24 |
                         (uint64_t)r.samples << 40 | (uint64_t)r.writes_color << 48;
    WGPURenderPipeline &p = made[key];
    if (p) return p;
    const char *const fragment = r.job == Job::Blit ? BLIT : r.job == Job::Clear ? CLEAR : RESOLVE;
    WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
    target.format = r.color;
    target.writeMask = r.writes_color ? WGPUColorWriteMask_All : WGPUColorWriteMask_None;
    WGPUFragmentState f = WGPU_FRAGMENT_STATE_INIT;
    f.module = module_of(fragment);
    f.entryPoint = text("main");
    f.targetCount = r.color == WGPUTextureFormat_Undefined ? 0 : 1;
    f.targets = &target;
    WGPUDepthStencilState depth = WGPU_DEPTH_STENCIL_STATE_INIT;
    depth.format = r.depth;
    depth.depthCompare = WGPUCompareFunction_Always;
    depth.depthWriteEnabled = r.writes_color ? WGPUOptionalBool_False : WGPUOptionalBool_True;
    WGPURenderPipelineDescriptor d = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    d.vertex.module = f.module;
    d.vertex.entryPoint = text("corner");
    d.fragment = &f;
    d.multisample.count = r.samples;
    if (r.depth != WGPUTextureFormat_Undefined) d.depthStencil = &depth;
    return p = wgpuDeviceCreateRenderPipeline(context().device, &d);
}

WGPUBuffer settings_of(const float values[8]) {
    WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
    d.size = 8 * sizeof(float);
    d.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
    WGPUBuffer b = wgpuDeviceCreateBuffer(context().device, &d);
    wgpuQueueWriteBuffer(context().queue, b, 0, values, d.size);
    return b;
}

void draw(WGPURenderPassEncoder pass, const Recipe &recipe, const float values[8], WGPUTextureView source, WGPUSampler sampler) {
    WGPURenderPipeline pipeline = pipeline_of(recipe);
    WGPUBuffer settings = settings_of(values);
    WGPUBindGroupEntry entries[3] = { WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT };
    entries[0].binding = 0; entries[0].buffer = settings; entries[0].size = 8 * sizeof(float);
    entries[1].binding = 1; entries[1].textureView = source;
    entries[2].binding = 2; entries[2].sampler = sampler;
    WGPUBindGroupDescriptor g = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    g.layout = wgpuRenderPipelineGetBindGroupLayout(pipeline, 0);
    g.entryCount = sampler ? 3 : source ? 2 : 1;
    g.entries = entries;
    WGPUBindGroup group = wgpuDeviceCreateBindGroup(context().device, &g);
    wgpuRenderPassEncoderSetPipeline(pass, pipeline);
    wgpuRenderPassEncoderSetBindGroup(pass, 0, group, 0, nullptr);
    wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    wgpuBindGroupRelease(group);
    wgpuBindGroupLayoutRelease(g.layout);
    wgpuBufferRelease(settings);
}

WGPUTextureView one_picture(const Image &image, uint32_t mip, uint32_t layer) {
    WGPUTextureViewDescriptor v = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    v.dimension = WGPUTextureViewDimension_2D;
    v.baseMipLevel = mip; v.mipLevelCount = 1;
    v.baseArrayLayer = layer; v.arrayLayerCount = 1;
    return wgpuTextureCreateView(image.texture, &v);
}

WGPUSampler blit_sampler(bool linear) {
    static WGPUSampler made[2] = {};
    if (made[linear]) return made[linear];
    WGPUSamplerDescriptor d = WGPU_SAMPLER_DESCRIPTOR_INIT;
    if (linear) d.magFilter = d.minFilter = WGPUFilterMode_Linear;
    return made[linear] = wgpuDeviceCreateSampler(context().device, &d);
}

} // namespace

void blit(CommandBuffer &cb, Image &from, uint32_t from_mip, uint32_t from_layer, const BlitRect &source,
          Image &to, uint32_t to_mip, uint32_t to_layer, const BlitRect &target, bool linear) {
    const float w = (float)std::max(1u, from.info.extent.width >> from_mip);
    const float h = (float)std::max(1u, from.info.extent.height >> from_mip);
    const float values[8] = { source.x0 / w, source.y0 / h, source.x1 / w, source.y1 / h,
                              target.x0, target.y0, target.x1, target.y1 };
    WGPURenderPassColorAttachment a = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    a.view = one_picture(to, to_mip, to_layer);
    a.loadOp = WGPULoadOp_Load;
    a.storeOp = WGPUStoreOp_Store;
    WGPURenderPassDescriptor d = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    d.colorAttachmentCount = 1;
    d.colorAttachments = &a;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(cb.encoder, &d);
    wgpuRenderPassEncoderSetViewport(pass, std::min(target.x0, target.x1), std::min(target.y0, target.y1),
                                     std::abs(target.x1 - target.x0), std::abs(target.y1 - target.y0), 0, 1);
    WGPUTextureView in = one_picture(from, from_mip, from_layer);
    draw(pass, { Job::Blit, to.format->texture, WGPUTextureFormat_Undefined, 1, true }, values, in, blit_sampler(linear));
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
    wgpuTextureViewRelease(in);
    wgpuTextureViewRelease(a.view);
}

void clear_in_pass(CommandBuffer &cb, const float color[4], bool depth, float depth_value, const VkRect2D &area) {
    const PassTargets &t = cb.targets;
    const WGPUTextureFormat format = t.colors.empty() ? WGPUTextureFormat_Undefined : t.colors[0];
    float values[8] = {};
    if (!depth) std::memcpy(values, color, 4 * sizeof(float));
    values[4] = depth ? depth_value : 0.0f;
    wgpuRenderPassEncoderSetScissorRect(cb.pass, area.offset.x, area.offset.y, area.extent.width, area.extent.height);
    draw(cb.pass, { Job::Clear, format, t.depth, t.samples, !depth }, values, nullptr, nullptr);
}

void resolve_depth(CommandBuffer &cb, const DepthResolve &what) {
    const float values[8] = {};
    WGPURenderPassDepthStencilAttachment a = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    a.view = what.to->view;
    a.depthLoadOp = WGPULoadOp_Clear;
    a.depthStoreOp = WGPUStoreOp_Store;
    a.depthClearValue = 0.0f;
    WGPURenderPassDescriptor d = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    d.depthStencilAttachment = &a;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(cb.encoder, &d);
    draw(pass, { Job::Resolve, WGPUTextureFormat_Undefined, what.to->image->format->texture, 1, false }, values,
         what.from->view, nullptr);
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
}

} // namespace daiweb
