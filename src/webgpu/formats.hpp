// What a VkFormat is in WebGPU.
#ifndef DAI_WEBGPU_FORMATS_HPP
#define DAI_WEBGPU_FORMATS_HPP

#include <vulkan/vulkan.h>
#include <webgpu/webgpu.h>

namespace daiweb {

struct Format {
    VkFormat vk;
    WGPUTextureFormat texture;      // Undefined: only usable for vertices
    WGPUVertexFormat vertex;        // 0: only usable for textures
    uint32_t block;                 // texels along the edge of one block
    uint32_t bytes;                 // of one block
    bool renderable;
    bool widened = false;            // 16 bit unorm kept as 32 bit floats, converted on upload
};

// nullptr: the browser has no such format on this device.
const Format *format_of(VkFormat format);
VkFormatFeatureFlags format_features(VkFormat format);

WGPUCompareFunction compare_of(VkCompareOp op);

} // namespace daiweb

#endif
