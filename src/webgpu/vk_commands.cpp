// Command pools and buffers, barriers and everything that copies.
#include "commands.hpp"

#include <algorithm>

using namespace daiweb;

namespace daiweb {

void CommandBuffer::reset() {
    if (pass) wgpuRenderPassEncoderRelease(pass);
    if (encoder) wgpuCommandEncoderRelease(encoder);
    if (finished) wgpuCommandBufferRelease(finished);
    for (Readback &r : readbacks) wgpuBufferRelease(r.staging);
    *this = CommandBuffer();
}

} // namespace daiweb

namespace {

const uint32_t ROW_ALIGNMENT = 256;     // WebGPU's rule for buffer rows of a texture copy

uint32_t blocks(uint32_t texels, uint32_t block) { return (texels + block - 1) / block; }

WGPUTexelCopyTextureInfo place(const Image &image, uint32_t mip, uint32_t layer, VkOffset3D at) {
    WGPUTexelCopyTextureInfo t = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    t.texture = image.texture;
    t.mipLevel = mip;
    t.origin = { (uint32_t)at.x, (uint32_t)at.y,
                 image.info.imageType == VK_IMAGE_TYPE_3D ? (uint32_t)at.z : layer };
    return t;
}

// Extent of a copy: whole blocks, and layers or slices as the third edge.
WGPUExtent3D size_of(const Image &image, const VkExtent3D &e, uint32_t layers) {
    const uint32_t b = image.format->block;
    return { blocks(e.width, b) * b, blocks(e.height, b) * b,
             image.info.imageType == VK_IMAGE_TYPE_3D ? e.depth : layers };
}

// Straight from the wasm heap: no staging buffer and no row alignment.
void write_picture(const Buffer &from, const Image &to, const VkBufferImageCopy &region) {
    const uint32_t b = to.format->block;
    const uint32_t row_texels = region.bufferRowLength ? region.bufferRowLength : region.imageExtent.width;
    const uint32_t rows = blocks(region.bufferImageHeight ? region.bufferImageHeight : region.imageExtent.height, b);
    const uint32_t row = blocks(row_texels, b) * to.format->bytes;
    const WGPUExtent3D size = size_of(to, region.imageExtent, region.imageSubresource.layerCount);
    WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    layout.bytesPerRow = row;
    layout.rowsPerImage = rows;
    const WGPUTexelCopyTextureInfo target = place(to, region.imageSubresource.mipLevel,
                                                  region.imageSubresource.baseArrayLayer, region.imageOffset);
    const size_t bytes = (size_t)row * rows * size.depthOrArrayLayers;
    const uint8_t *data = from.host() + region.bufferOffset;
    std::vector<float> wide;
    if (to.format->widened) {
        const uint16_t *narrow = reinterpret_cast<const uint16_t *>(data);
        wide.resize(bytes / sizeof(float));
        for (size_t i = 0; i < wide.size(); ++i) wide[i] = narrow[i] / 65535.0f;
        data = reinterpret_cast<const uint8_t *>(wide.data());
    }
    wgpuQueueWriteTexture(context().queue, &target, data, bytes, &layout, &size);
}

} // namespace

VKAPI_ATTR VkResult VKAPI_CALL vkCreateCommandPool(VkDevice, const VkCommandPoolCreateInfo *, const VkAllocationCallbacks *,
                                                   VkCommandPool *out) {
    *out = handle<VkCommandPool>(new CommandPool());
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyCommandPool(VkDevice, VkCommandPool pool, const VkAllocationCallbacks *) {
    CommandPool *p = object<CommandPool>(pool);
    if (!p) return;
    for (CommandBuffer *cb : p->buffers) {
        cb->reset();
        delete cb;
    }
    delete p;
}

VKAPI_ATTR VkResult VKAPI_CALL vkAllocateCommandBuffers(VkDevice, const VkCommandBufferAllocateInfo *info, VkCommandBuffer *out) {
    CommandPool *p = object<CommandPool>(info->commandPool);
    for (uint32_t i = 0; i < info->commandBufferCount; ++i) {
        CommandBuffer *cb = new CommandBuffer();
        p->buffers.push_back(cb);
        out[i] = handle<VkCommandBuffer>(cb);
    }
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkFreeCommandBuffers(VkDevice, VkCommandPool pool, uint32_t count, const VkCommandBuffer *buffers) {
    CommandPool *p = object<CommandPool>(pool);
    for (uint32_t i = 0; i < count; ++i) {
        CommandBuffer *cb = commands(buffers[i]);
        if (!cb) continue;
        p->buffers.erase(std::remove(p->buffers.begin(), p->buffers.end(), cb), p->buffers.end());
        cb->reset();
        delete cb;
    }
}

VKAPI_ATTR VkResult VKAPI_CALL vkBeginCommandBuffer(VkCommandBuffer buffer, const VkCommandBufferBeginInfo *) {
    CommandBuffer *cb = commands(buffer);
    cb->reset();
    cb->encoder = wgpuDeviceCreateCommandEncoder(context().device, nullptr);
    return VK_SUCCESS;
}

VKAPI_ATTR VkResult VKAPI_CALL vkEndCommandBuffer(VkCommandBuffer buffer) {
    CommandBuffer *cb = commands(buffer);
    resolve_timestamps(*cb);
    cb->finished = wgpuCommandEncoderFinish(cb->encoder, nullptr);
    return cb->finished ? VK_SUCCESS : VK_ERROR_UNKNOWN;
}

VKAPI_ATTR VkResult VKAPI_CALL vkResetCommandBuffer(VkCommandBuffer buffer, VkCommandBufferResetFlags) {
    commands(buffer)->reset();
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkCmdPipelineBarrier2(VkCommandBuffer, const VkDependencyInfo *) {}

VKAPI_ATTR void VKAPI_CALL vkCmdCopyBuffer(VkCommandBuffer buffer, VkBuffer source, VkBuffer target, uint32_t count,
                                           const VkBufferCopy *regions) {
    CommandBuffer *cb = commands(buffer);
    Buffer *from = object<Buffer>(source), *to = object<Buffer>(target);
    for (uint32_t i = 0; i < count; ++i) {
        const VkBufferCopy &r = regions[i];
        if ((r.srcOffset | r.dstOffset | r.size) & 3) report("a copy not made of whole words", std::to_string(r.size));
        if (from->host()) cb->range_uploads.push_back({ from, { r.srcOffset, r.size } });
        wgpuCommandEncoderCopyBufferToBuffer(cb->encoder, from->gpu, r.srcOffset, to->gpu, r.dstOffset, (r.size + 3) & ~3ull);
    }
}

VKAPI_ATTR void VKAPI_CALL vkCmdCopyBufferToImage(VkCommandBuffer buffer, VkBuffer source, VkImage target, VkImageLayout,
                                                  uint32_t count, const VkBufferImageCopy *regions) {
    CommandBuffer *cb = commands(buffer);
    Buffer *from = object<Buffer>(source);
    Image *to = object<Image>(target);
    for (uint32_t i = 0; i < count; ++i) {
        const VkBufferImageCopy &r = regions[i];
        if (from->host()) {
            write_picture(*from, *to, r);
            continue;
        }
        WGPUTexelCopyBufferInfo in = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        in.buffer = from->gpu;
        in.layout.offset = r.bufferOffset;
        in.layout.bytesPerRow = blocks(r.imageExtent.width, to->format->block) * to->format->bytes;
        in.layout.rowsPerImage = blocks(r.imageExtent.height, to->format->block);
        const WGPUTexelCopyTextureInfo out = place(*to, r.imageSubresource.mipLevel, r.imageSubresource.baseArrayLayer, r.imageOffset);
        const WGPUExtent3D size = size_of(*to, r.imageExtent, r.imageSubresource.layerCount);
        wgpuCommandEncoderCopyBufferToTexture(cb->encoder, &in, &out, &size);
    }
}

// Into a buffer the CPU reads: through a mapped buffer with padded rows, unpadded when waited for.
VKAPI_ATTR void VKAPI_CALL vkCmdCopyImageToBuffer(VkCommandBuffer buffer, VkImage source, VkImageLayout, VkBuffer target,
                                                  uint32_t count, const VkBufferImageCopy *regions) {
    CommandBuffer *cb = commands(buffer);
    Image *from = object<Image>(source);
    Buffer *to = object<Buffer>(target);
    for (uint32_t i = 0; i < count; ++i) {
        const VkBufferImageCopy &r = regions[i];
        const WGPUExtent3D size = size_of(*from, r.imageExtent, r.imageSubresource.layerCount);
        Readback back;
        back.row = blocks(r.imageExtent.width, from->format->block) * from->format->bytes;
        back.padded_row = (back.row + ROW_ALIGNMENT - 1) / ROW_ALIGNMENT * ROW_ALIGNMENT;
        back.rows = blocks(r.imageExtent.height, from->format->block) * size.depthOrArrayLayers;
        back.bytes = (uint64_t)back.padded_row * back.rows;
        WGPUBufferDescriptor d = WGPU_BUFFER_DESCRIPTOR_INIT;
        d.size = back.bytes;
        d.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
        back.staging = wgpuDeviceCreateBuffer(context().device, &d);
        if (!to->host()) { report("a picture can only be copied into memory the CPU reads"); continue; }
        back.to = to->host() + r.bufferOffset;
        const WGPUTexelCopyTextureInfo in = place(*from, r.imageSubresource.mipLevel, r.imageSubresource.baseArrayLayer, r.imageOffset);
        WGPUTexelCopyBufferInfo out = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
        out.buffer = back.staging;
        out.layout.bytesPerRow = back.padded_row;
        out.layout.rowsPerImage = blocks(r.imageExtent.height, from->format->block);
        wgpuCommandEncoderCopyTextureToBuffer(cb->encoder, &in, &out, &size);
        cb->readbacks.push_back(back);
    }
}

VKAPI_ATTR void VKAPI_CALL vkCmdCopyImage(VkCommandBuffer buffer, VkImage source, VkImageLayout, VkImage target,
                                          VkImageLayout, uint32_t count, const VkImageCopy *regions) {
    CommandBuffer *cb = commands(buffer);
    Image *from = object<Image>(source), *to = object<Image>(target);
    for (uint32_t i = 0; i < count; ++i) {
        const VkImageCopy &r = regions[i];
        const WGPUTexelCopyTextureInfo in = place(*from, r.srcSubresource.mipLevel, r.srcSubresource.baseArrayLayer, r.srcOffset);
        const WGPUTexelCopyTextureInfo out = place(*to, r.dstSubresource.mipLevel, r.dstSubresource.baseArrayLayer, r.dstOffset);
        const Image &deep = from->info.imageType == VK_IMAGE_TYPE_3D ? *from : *to;
        const WGPUExtent3D size = size_of(deep, r.extent, r.srcSubresource.layerCount);
        wgpuCommandEncoderCopyTextureToTexture(cb->encoder, &in, &out, &size);
    }
}

VKAPI_ATTR void VKAPI_CALL vkCmdBlitImage(VkCommandBuffer buffer, VkImage source, VkImageLayout, VkImage target,
                                          VkImageLayout, uint32_t count, const VkImageBlit *regions, VkFilter filter) {
    CommandBuffer *cb = commands(buffer);
    for (uint32_t i = 0; i < count; ++i) {
        const VkImageBlit &r = regions[i];
        const BlitRect in{ (float)r.srcOffsets[0].x, (float)r.srcOffsets[0].y, (float)r.srcOffsets[1].x, (float)r.srcOffsets[1].y };
        const BlitRect out{ (float)r.dstOffsets[0].x, (float)r.dstOffsets[0].y, (float)r.dstOffsets[1].x, (float)r.dstOffsets[1].y };
        for (uint32_t l = 0; l < r.srcSubresource.layerCount; ++l)
            blit(*cb, *object<Image>(source), r.srcSubresource.mipLevel, r.srcSubresource.baseArrayLayer + l, in,
                 *object<Image>(target), r.dstSubresource.mipLevel, r.dstSubresource.baseArrayLayer + l, out,
                 filter == VK_FILTER_LINEAR);
    }
}

VKAPI_ATTR void VKAPI_CALL vkCmdClearColorImage(VkCommandBuffer buffer, VkImage image, VkImageLayout,
                                                const VkClearColorValue *color, uint32_t count,
                                                const VkImageSubresourceRange *ranges) {
    CommandBuffer *cb = commands(buffer);
    Image *i = object<Image>(image);
    for (uint32_t n = 0; n < count; ++n) {
        const VkImageSubresourceRange &r = ranges[n];
        const uint32_t mips = r.levelCount == VK_REMAINING_MIP_LEVELS ? i->info.mipLevels - r.baseMipLevel : r.levelCount;
        const uint32_t layers = r.layerCount == VK_REMAINING_ARRAY_LAYERS ? i->info.arrayLayers - r.baseArrayLayer : r.layerCount;
        for (uint32_t mip = r.baseMipLevel; mip < r.baseMipLevel + mips; ++mip)
            for (uint32_t layer = r.baseArrayLayer; layer < r.baseArrayLayer + layers; ++layer) {
                WGPUTextureViewDescriptor v = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
                v.dimension = WGPUTextureViewDimension_2D;
                v.baseMipLevel = mip; v.mipLevelCount = 1;
                v.baseArrayLayer = layer; v.arrayLayerCount = 1;
                WGPURenderPassColorAttachment a = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
                a.view = wgpuTextureCreateView(i->texture, &v);
                a.loadOp = WGPULoadOp_Clear;
                a.storeOp = WGPUStoreOp_Store;
                a.clearValue = { color->float32[0], color->float32[1], color->float32[2], color->float32[3] };
                WGPURenderPassDescriptor p = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
                p.colorAttachmentCount = 1;
                p.colorAttachments = &a;
                WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(cb->encoder, &p);
                wgpuRenderPassEncoderEnd(pass);
                wgpuRenderPassEncoderRelease(pass);
                wgpuTextureViewRelease(a.view);
            }
    }
}
