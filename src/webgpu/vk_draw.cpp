// Render passes, state and draws.
#include "commands.hpp"

#include <algorithm>

using namespace daiweb;

namespace {

WGPULoadOp load_of(VkAttachmentLoadOp op) { return op == VK_ATTACHMENT_LOAD_OP_LOAD ? WGPULoadOp_Load : WGPULoadOp_Clear; }

WGPUStoreOp store_of(VkAttachmentStoreOp op) {
    return op == VK_ATTACHMENT_STORE_OP_STORE ? WGPUStoreOp_Store : WGPUStoreOp_Discard;
}

void target_size(PassTargets *t, const ImageView &view) {
    t->width = std::max(1u, view.image->info.extent.width >> view.mip);
    t->height = std::max(1u, view.image->info.extent.height >> view.mip);
    t->samples = (uint32_t)view.image->info.samples;
}

WGPURenderPassColorAttachment color_of(const VkRenderingAttachmentInfo &a, PassTargets *targets) {
    WGPURenderPassColorAttachment out = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    const ImageView *view = object<ImageView>(a.imageView);
    out.view = view->view;
    out.loadOp = load_of(a.loadOp);
    out.storeOp = store_of(a.storeOp);
    const float *c = a.clearValue.color.float32;
    out.clearValue = { c[0], c[1], c[2], c[3] };
    if (a.resolveMode != VK_RESOLVE_MODE_NONE && a.resolveImageView)
        out.resolveTarget = object<ImageView>(a.resolveImageView)->view;
    targets->colors.push_back(view->image->format->texture);
    target_size(targets, *view);
    return out;
}

WGPURenderPassDepthStencilAttachment depth_of(CommandBuffer &cb, const VkRenderingAttachmentInfo &a) {
    WGPURenderPassDepthStencilAttachment out = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
    ImageView *view = object<ImageView>(a.imageView);
    out.view = view->view;
    out.depthLoadOp = load_of(a.loadOp);
    out.depthStoreOp = store_of(a.storeOp);
    out.depthClearValue = a.clearValue.depthStencil.depth;
    if (a.resolveMode != VK_RESOLVE_MODE_NONE && a.resolveImageView) {
        cb.depth_resolve = { view, object<ImageView>(a.resolveImageView) };
        out.depthStoreOp = WGPUStoreOp_Store;       // read by the pass that resolves it
    }
    cb.targets.depth = view->image->format->texture;
    target_size(&cb.targets, *view);
    return out;
}

void set_scissor(CommandBuffer &cb, const VkRect2D &r) {
    const int32_t x = std::min<int32_t>(std::max(0, r.offset.x), cb.targets.width);
    const int32_t y = std::min<int32_t>(std::max(0, r.offset.y), cb.targets.height);
    const uint32_t w = std::min<uint32_t>(r.extent.width, cb.targets.width - x);
    const uint32_t h = std::min<uint32_t>(r.extent.height, cb.targets.height - y);
    wgpuRenderPassEncoderSetScissorRect(cb.pass, x, y, w, h);
}

} // namespace

VKAPI_ATTR void VKAPI_CALL vkCmdBeginRendering(VkCommandBuffer buffer, const VkRenderingInfo *info) {
    CommandBuffer &cb = *commands(buffer);
    cb.targets = PassTargets();
    cb.depth_resolve = DepthResolve();
    std::vector<WGPURenderPassColorAttachment> colors;
    for (uint32_t i = 0; i < info->colorAttachmentCount; ++i) colors.push_back(color_of(info->pColorAttachments[i], &cb.targets));
    WGPURenderPassDescriptor d = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    d.colorAttachmentCount = colors.size();
    d.colorAttachments = colors.data();
    WGPURenderPassDepthStencilAttachment depth;
    if (info->pDepthAttachment && info->pDepthAttachment->imageView) {
        depth = depth_of(cb, *info->pDepthAttachment);
        d.depthStencilAttachment = &depth;
    }
    cb.pass = wgpuCommandEncoderBeginRenderPass(cb.encoder, &d);
    cb.pipeline = nullptr;
    cb.pipeline_changed = cb.sets_changed = cb.push_changed = true;
}

VKAPI_ATTR void VKAPI_CALL vkCmdEndRendering(VkCommandBuffer buffer) {
    CommandBuffer &cb = *commands(buffer);
    wgpuRenderPassEncoderEnd(cb.pass);
    wgpuRenderPassEncoderRelease(cb.pass);
    cb.pass = nullptr;
    if (cb.depth_resolve.to) resolve_depth(cb, cb.depth_resolve);
}

VKAPI_ATTR void VKAPI_CALL vkCmdSetViewport(VkCommandBuffer buffer, uint32_t, uint32_t count, const VkViewport *v) {
    CommandBuffer &cb = *commands(buffer);
    if (count && cb.pass) wgpuRenderPassEncoderSetViewport(cb.pass, v->x, v->y, v->width, v->height, v->minDepth, v->maxDepth);
}

VKAPI_ATTR void VKAPI_CALL vkCmdSetScissor(VkCommandBuffer buffer, uint32_t, uint32_t count, const VkRect2D *rects) {
    CommandBuffer &cb = *commands(buffer);
    if (!count || !cb.pass) return;
    cb.scissor = rects[0];
    set_scissor(cb, rects[0]);
}

VKAPI_ATTR void VKAPI_CALL vkCmdBindPipeline(VkCommandBuffer buffer, VkPipelineBindPoint, VkPipeline pipeline) {
    CommandBuffer &cb = *commands(buffer);
    Pipeline *p = object<Pipeline>(pipeline);
    if (!p || p == cb.pipeline) return;
    cb.pipeline = p;
    cb.pipeline_changed = true;
    wgpuRenderPassEncoderSetPipeline(cb.pass, p->pipeline);
}

VKAPI_ATTR void VKAPI_CALL vkCmdBindDescriptorSets(VkCommandBuffer buffer, VkPipelineBindPoint, VkPipelineLayout,
                                                   uint32_t first, uint32_t count, const VkDescriptorSet *sets,
                                                   uint32_t offset_count, const uint32_t *offsets) {
    CommandBuffer &cb = *commands(buffer);
    uint32_t taken = 0;
    for (uint32_t i = 0; i < count && first + i < GROUPS; ++i) {
        BoundSet &bound = cb.sets[first + i];
        bound.set = object<DescriptorSet>(sets[i]);
        bound.offsets.clear();
        if (!bound.set) continue;
        for (const auto &b : bound.set->layout->bindings)
            if (b.descriptorType == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC && taken < offset_count)
                bound.offsets.push_back(offsets[taken++]);
    }
    cb.sets_changed = true;
}

VKAPI_ATTR void VKAPI_CALL vkCmdPushConstants(VkCommandBuffer buffer, VkPipelineLayout, VkShaderStageFlags, uint32_t offset,
                                              uint32_t size, const void *values) {
    CommandBuffer &cb = *commands(buffer);
    if (offset + size > PUSH_SLOT) return report("push constants larger than a slot", std::to_string(offset + size));
    std::memcpy(cb.push + offset, values, size);
    cb.push_changed = true;
}

VKAPI_ATTR void VKAPI_CALL vkCmdBindVertexBuffers(VkCommandBuffer buffer, uint32_t first, uint32_t count,
                                                  const VkBuffer *buffers, const VkDeviceSize *offsets) {
    CommandBuffer &cb = *commands(buffer);
    for (uint32_t i = 0; i < count; ++i) {
        Buffer *b = object<Buffer>(buffers[i]);
        if (!b) continue;
        cb.uses(b);
        wgpuRenderPassEncoderSetVertexBuffer(cb.pass, first + i, b->gpu, offsets[i], WGPU_WHOLE_SIZE);
    }
}

VKAPI_ATTR void VKAPI_CALL vkCmdBindIndexBuffer(VkCommandBuffer buffer, VkBuffer index, VkDeviceSize offset, VkIndexType type) {
    CommandBuffer &cb = *commands(buffer);
    Buffer *b = object<Buffer>(index);
    cb.uses(b);
    wgpuRenderPassEncoderSetIndexBuffer(cb.pass, b->gpu, type == VK_INDEX_TYPE_UINT16 ? WGPUIndexFormat_Uint16
                                        : WGPUIndexFormat_Uint32, offset, WGPU_WHOLE_SIZE);
}

VKAPI_ATTR void VKAPI_CALL vkCmdDraw(VkCommandBuffer buffer, uint32_t vertices, uint32_t instances, uint32_t first_vertex,
                                     uint32_t first_instance) {
    CommandBuffer &cb = *commands(buffer);
    if (!cb.pipeline) return;
    bind_for_draw(cb);
    wgpuRenderPassEncoderDraw(cb.pass, vertices, instances, first_vertex, first_instance);
}

VKAPI_ATTR void VKAPI_CALL vkCmdDrawIndexed(VkCommandBuffer buffer, uint32_t indices, uint32_t instances, uint32_t first_index,
                                            int32_t vertex_offset, uint32_t first_instance) {
    CommandBuffer &cb = *commands(buffer);
    if (!cb.pipeline) return;
    bind_for_draw(cb);
    wgpuRenderPassEncoderDrawIndexed(cb.pass, indices, instances, first_index, vertex_offset, first_instance);
}

VKAPI_ATTR void VKAPI_CALL vkCmdClearAttachments(VkCommandBuffer buffer, uint32_t count, const VkClearAttachment *what,
                                                 uint32_t rect_count, const VkClearRect *rects) {
    CommandBuffer &cb = *commands(buffer);
    for (uint32_t i = 0; i < count; ++i)
        for (uint32_t r = 0; r < rect_count; ++r)
            clear_in_pass(cb, what[i].clearValue.color.float32, what[i].aspectMask == VK_IMAGE_ASPECT_DEPTH_BIT,
                          what[i].clearValue.depthStencil.depth, rects[r].rect);
    set_scissor(cb, cb.scissor);
    cb.pipeline = nullptr;      // the clearing draw bound its own
}
