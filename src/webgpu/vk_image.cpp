// Images, views and samplers. Layouts and barriers do not exist in WebGPU.
#include "objects.hpp"

#include <algorithm>

using namespace daiweb;

namespace {

WGPUTextureUsage usage_of(const VkImageCreateInfo &i, const Format &f) {
    WGPUTextureUsage out = WGPUTextureUsage_CopySrc | WGPUTextureUsage_CopyDst | WGPUTextureUsage_TextureBinding;
    // blits, clears and depth resolves are drawn here, so what Vulkan only copies into must be drawable
    const VkImageUsageFlags drawn = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                    VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    const bool can = (format_features(i.format) &
                      (VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT)) != 0;
    if ((i.usage & drawn) && can && f.block == 1 && i.imageType == VK_IMAGE_TYPE_2D) out |= WGPUTextureUsage_RenderAttachment;
    if (i.samples != VK_SAMPLE_COUNT_1_BIT)
        out = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_TextureBinding;
    return out;
}

WGPUTextureViewDimension dimension_of(VkImageViewType type) {
    switch (type) {
        case VK_IMAGE_VIEW_TYPE_2D_ARRAY: return WGPUTextureViewDimension_2DArray;
        case VK_IMAGE_VIEW_TYPE_3D: return WGPUTextureViewDimension_3D;
        case VK_IMAGE_VIEW_TYPE_CUBE: return WGPUTextureViewDimension_Cube;
        case VK_IMAGE_VIEW_TYPE_CUBE_ARRAY: return WGPUTextureViewDimension_CubeArray;
        default: return WGPUTextureViewDimension_2D;
    }
}

WGPUAddressMode address_of(VkSamplerAddressMode mode) {
    switch (mode) {
        case VK_SAMPLER_ADDRESS_MODE_REPEAT: return WGPUAddressMode_Repeat;
        case VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT: return WGPUAddressMode_MirrorRepeat;
        default: return WGPUAddressMode_ClampToEdge;
    }
}

WGPUFilterMode filter_of(VkFilter f) { return f == VK_FILTER_LINEAR ? WGPUFilterMode_Linear : WGPUFilterMode_Nearest; }

WGPUSamplerDescriptor sampler_of(const VkSamplerCreateInfo &i) {
    WGPUSamplerDescriptor d = WGPU_SAMPLER_DESCRIPTOR_INIT;
    d.addressModeU = address_of(i.addressModeU);
    d.addressModeV = address_of(i.addressModeV);
    d.addressModeW = address_of(i.addressModeW);
    d.magFilter = filter_of(i.magFilter);
    d.minFilter = filter_of(i.minFilter);
    d.mipmapFilter = i.mipmapMode == VK_SAMPLER_MIPMAP_MODE_LINEAR ? WGPUMipmapFilterMode_Linear : WGPUMipmapFilterMode_Nearest;
    d.lodMinClamp = std::max(0.0f, i.minLod);
    d.lodMaxClamp = std::max(d.lodMinClamp, std::min(32.0f, i.maxLod));
    if (i.compareEnable) d.compare = compare_of(i.compareOp);
    const bool all_linear = i.magFilter == VK_FILTER_LINEAR && i.minFilter == VK_FILTER_LINEAR &&
                            i.mipmapMode == VK_SAMPLER_MIPMAP_MODE_LINEAR;
    if (i.anisotropyEnable && all_linear) d.maxAnisotropy = (uint16_t)std::max(1.0f, i.maxAnisotropy);
    return d;
}

} // namespace

VKAPI_ATTR VkResult VKAPI_CALL vkCreateImage(VkDevice, const VkImageCreateInfo *info, const VkAllocationCallbacks *,
                                             VkImage *out) {
    const Format *f = format_of(info->format);
    if (!f || f->texture == WGPUTextureFormat_Undefined) {
        report("no such texture format", std::to_string((int)info->format));
        return VK_ERROR_FORMAT_NOT_SUPPORTED;
    }
    Image *image = new Image();
    image->info = *info;
    image->format = f;
    WGPUTextureDescriptor d = WGPU_TEXTURE_DESCRIPTOR_INIT;
    d.usage = usage_of(*info, *f);
    d.dimension = info->imageType == VK_IMAGE_TYPE_3D ? WGPUTextureDimension_3D : WGPUTextureDimension_2D;
    // compressed textures are made of whole blocks
    d.size = { (info->extent.width + f->block - 1) / f->block * f->block,
               (info->extent.height + f->block - 1) / f->block * f->block,
               info->imageType == VK_IMAGE_TYPE_3D ? info->extent.depth : info->arrayLayers };
    d.format = f->texture;
    d.mipLevelCount = info->mipLevels;
    d.sampleCount = (uint32_t)info->samples;
    image->texture = wgpuDeviceCreateTexture(context().device, &d);
    *out = handle<VkImage>(image);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyImage(VkDevice, VkImage image, const VkAllocationCallbacks *) {
    Image *i = object<Image>(image);
    if (!i) return;
    wgpuTextureRelease(i->texture);
    delete i;
}

VKAPI_ATTR void VKAPI_CALL vkGetImageMemoryRequirements(VkDevice, VkImage image, VkMemoryRequirements *out) {
    const Image *i = object<Image>(image);
    const VkImageCreateInfo &info = i->info;
    VkDeviceSize bytes = (VkDeviceSize)((info.extent.width + i->format->block - 1) / i->format->block) *
                         ((info.extent.height + i->format->block - 1) / i->format->block) * i->format->bytes *
                         info.extent.depth * info.arrayLayers * (uint32_t)info.samples;
    if (info.mipLevels > 1) bytes += bytes / 3;
    *out = { bytes, 256, 3 };
}

VKAPI_ATTR VkResult VKAPI_CALL vkBindImageMemory(VkDevice, VkImage, VkDeviceMemory, VkDeviceSize) { return VK_SUCCESS; }

VKAPI_ATTR VkResult VKAPI_CALL vkCreateImageView(VkDevice, const VkImageViewCreateInfo *info, const VkAllocationCallbacks *,
                                                 VkImageView *out) {
    ImageView *v = new ImageView();
    v->image = object<Image>(info->image);
    const VkImageSubresourceRange &range = info->subresourceRange;
    const VkImageCreateInfo &image = v->image->info;
    v->dimension = dimension_of(info->viewType);
    v->mip = range.baseMipLevel;
    v->mips = range.levelCount == VK_REMAINING_MIP_LEVELS ? image.mipLevels - v->mip : range.levelCount;
    v->layer = range.baseArrayLayer;
    v->layers = range.layerCount == VK_REMAINING_ARRAY_LAYERS ? image.arrayLayers - v->layer : range.layerCount;
    WGPUTextureViewDescriptor d = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
    d.dimension = v->dimension;
    d.baseMipLevel = v->mip;
    d.mipLevelCount = v->mips;
    d.baseArrayLayer = v->dimension == WGPUTextureViewDimension_3D ? 0 : v->layer;
    d.arrayLayerCount = v->dimension == WGPUTextureViewDimension_3D ? 1 : v->layers;
    v->view = wgpuTextureCreateView(v->image->texture, &d);
    *out = handle<VkImageView>(v);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroyImageView(VkDevice, VkImageView view, const VkAllocationCallbacks *) {
    ImageView *v = object<ImageView>(view);
    if (!v) return;
    wgpuTextureViewRelease(v->view);
    delete v;
}

VKAPI_ATTR VkResult VKAPI_CALL vkCreateSampler(VkDevice, const VkSamplerCreateInfo *info, const VkAllocationCallbacks *,
                                               VkSampler *out) {
    Sampler *s = new Sampler();
    s->descriptor = sampler_of(*info);
    s->filtering = wgpuDeviceCreateSampler(context().device, &s->descriptor);
    *out = handle<VkSampler>(s);
    return VK_SUCCESS;
}

VKAPI_ATTR void VKAPI_CALL vkDestroySampler(VkDevice, VkSampler sampler, const VkAllocationCallbacks *) {
    Sampler *s = object<Sampler>(sampler);
    if (!s) return;
    wgpuSamplerRelease(s->filtering);
    if (s->nearest) wgpuSamplerRelease(s->nearest);
    delete s;
}
