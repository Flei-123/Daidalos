#include "formats.hpp"
#include "context.hpp"

namespace daiweb {
namespace {

const WGPUVertexFormat NO_VERTEX = (WGPUVertexFormat)0;
const WGPUTextureFormat NO_TEXTURE = WGPUTextureFormat_Undefined;

const Format FORMATS[] = {
    { VK_FORMAT_R8_UNORM, WGPUTextureFormat_R8Unorm, NO_VERTEX, 1, 1, true },
    { VK_FORMAT_R16_UNORM, WGPUTextureFormat_R32Float, NO_VERTEX, 1, 4, false, true },
    { VK_FORMAT_R8G8B8A8_UNORM, WGPUTextureFormat_RGBA8Unorm, WGPUVertexFormat_Unorm8x4, 1, 4, true },
    { VK_FORMAT_R8G8B8A8_SRGB, WGPUTextureFormat_RGBA8UnormSrgb, NO_VERTEX, 1, 4, true },
    { VK_FORMAT_R8G8B8A8_UINT, WGPUTextureFormat_RGBA8Uint, WGPUVertexFormat_Uint8x4, 1, 4, true },
    { VK_FORMAT_B8G8R8A8_UNORM, WGPUTextureFormat_BGRA8Unorm, NO_VERTEX, 1, 4, true },
    { VK_FORMAT_B8G8R8A8_SRGB, WGPUTextureFormat_BGRA8UnormSrgb, NO_VERTEX, 1, 4, true },
    { VK_FORMAT_R16G16_SFLOAT, WGPUTextureFormat_RG16Float, WGPUVertexFormat_Float16x2, 1, 4, true },
    { VK_FORMAT_R16G16B16A16_SFLOAT, WGPUTextureFormat_RGBA16Float, WGPUVertexFormat_Float16x4, 1, 8, true },
    { VK_FORMAT_B10G11R11_UFLOAT_PACK32, WGPUTextureFormat_RG11B10Ufloat, NO_VERTEX, 1, 4, true },
    { VK_FORMAT_E5B9G9R9_UFLOAT_PACK32, WGPUTextureFormat_RGB9E5Ufloat, NO_VERTEX, 1, 4, false },
    { VK_FORMAT_R32_SFLOAT, WGPUTextureFormat_R32Float, WGPUVertexFormat_Float32, 1, 4, true },
    { VK_FORMAT_R32_UINT, WGPUTextureFormat_R32Uint, WGPUVertexFormat_Uint32, 1, 4, true },
    { VK_FORMAT_R32G32_SFLOAT, WGPUTextureFormat_RG32Float, WGPUVertexFormat_Float32x2, 1, 8, true },
    { VK_FORMAT_R32G32B32_SFLOAT, NO_TEXTURE, WGPUVertexFormat_Float32x3, 1, 12, false },
    { VK_FORMAT_R32G32B32_UINT, NO_TEXTURE, WGPUVertexFormat_Uint32x3, 1, 12, false },
    { VK_FORMAT_R32G32B32A32_SFLOAT, WGPUTextureFormat_RGBA32Float, WGPUVertexFormat_Float32x4, 1, 16, true },
    { VK_FORMAT_D32_SFLOAT, WGPUTextureFormat_Depth32Float, NO_VERTEX, 1, 4, true },
    { VK_FORMAT_BC5_UNORM_BLOCK, WGPUTextureFormat_BC5RGUnorm, NO_VERTEX, 4, 16, false },
    { VK_FORMAT_BC7_UNORM_BLOCK, WGPUTextureFormat_BC7RGBAUnorm, NO_VERTEX, 4, 16, false },
    { VK_FORMAT_BC7_SRGB_BLOCK, WGPUTextureFormat_BC7RGBAUnormSrgb, NO_VERTEX, 4, 16, false },
};

bool available(const Format &f) {
    if (f.block > 1) return has_feature(WGPUFeatureName_TextureCompressionBC);
    if (f.widened) return has_feature(WGPUFeatureName_Float32Filterable);
    return true;
}

} // namespace

const Format *format_of(VkFormat format) {
    for (const Format &f : FORMATS)
        if (f.vk == format) return available(f) ? &f : nullptr;
    return nullptr;
}

VkFormatFeatureFlags format_features(VkFormat format) {
    const Format *f = format_of(format);
    if (!f || f->texture == NO_TEXTURE) return 0;
    VkFormatFeatureFlags flags = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_BLIT_SRC_BIT |
                                 VK_FORMAT_FEATURE_TRANSFER_SRC_BIT | VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
    const bool integer = format == VK_FORMAT_R32_UINT || format == VK_FORMAT_R8G8B8A8_UINT;
    const bool wide = f->widened || format == VK_FORMAT_R32_SFLOAT || format == VK_FORMAT_R32G32_SFLOAT ||
                      format == VK_FORMAT_R32G32B32A32_SFLOAT;
    if (!integer && (!wide || has_feature(WGPUFeatureName_Float32Filterable)))
        flags |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    if (format == VK_FORMAT_D32_SFLOAT) return flags | VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
    const bool packed = format == VK_FORMAT_B10G11R11_UFLOAT_PACK32;
    if (!f->renderable || (packed && !has_feature(WGPUFeatureName_RG11B10UfloatRenderable))) return flags;
    flags |= VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;
    if (!integer && (!wide || has_feature(WGPUFeatureName_Float32Blendable)))
        flags |= VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT;
    return flags;
}

WGPUCompareFunction compare_of(VkCompareOp op) {
    switch (op) {
        case VK_COMPARE_OP_NEVER: return WGPUCompareFunction_Never;
        case VK_COMPARE_OP_LESS: return WGPUCompareFunction_Less;
        case VK_COMPARE_OP_EQUAL: return WGPUCompareFunction_Equal;
        case VK_COMPARE_OP_LESS_OR_EQUAL: return WGPUCompareFunction_LessEqual;
        case VK_COMPARE_OP_GREATER: return WGPUCompareFunction_Greater;
        case VK_COMPARE_OP_NOT_EQUAL: return WGPUCompareFunction_NotEqual;
        case VK_COMPARE_OP_GREATER_OR_EQUAL: return WGPUCompareFunction_GreaterEqual;
        default: return WGPUCompareFunction_Always;
    }
}

} // namespace daiweb
