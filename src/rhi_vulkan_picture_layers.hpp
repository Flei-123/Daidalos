// Textures as layers of one image, for shaders that may need any of them at a pixel: rays end
// on every material, decals of all kinds lie on one wall. The layers are copies, smaller than
// the originals where those are large.
#ifndef DAI_RHI_VULKAN_PICTURE_LAYERS_HPP
#define DAI_RHI_VULKAN_PICTURE_LAYERS_HPP

#include "rhi_vulkan_image.hpp"

struct LayerSpec {
    VkFormat format = VK_FORMAT_R8G8B8A8_SRGB;
    uint32_t largest = 1024;            // texels along a side
    uint64_t budget = 256ull << 20;     // bytes; more layers than that get smaller ones
    uint32_t first_room = 16;           // layers
    VkSamplerAddressMode outside = VK_SAMPLER_ADDRESS_MODE_REPEAT;
};

struct PictureLayers;
PictureLayers *vk_picture_layers_create(dai_renderer *r, const LayerSpec &spec);
void vk_picture_layers_destroy(dai_renderer *r, PictureLayers *p);
// Makes room for all of `wanted`. Before the frame is recorded. The image, and with it the
// binding, may be another one afterwards.
void vk_picture_layers_prepare(dai_renderer *r, PictureLayers *p, std::vector<dai_texture> wanted);
// Copies what is new or has changed. Outside of any pass.
void vk_picture_layers_record(dai_renderer *r, PictureLayers *p);
// The layer of a texture, or -1: then its average colour has to do.
float vk_picture_layers_layer(const PictureLayers *p, dai_texture texture);
VkDescriptorImageInfo vk_picture_layers_binding(const PictureLayers *p);

#endif
