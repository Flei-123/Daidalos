// Daidalos - Vulkan backend: a photographed sky (include/dai_sky.h).
// shaders/include/sky.glsl reads it.

#include "dai_sky.h"
#include "rhi_vulkan_image.hpp"

#include <cstdio>

struct dai_sky_image {
    Image picture;
    VkSampler sampler = VK_NULL_HANDLE;
    bool shown = false;                         // false = a stand-in, the sky is painted
};

namespace {

enum { BIND_SKY = 11 };     // set 0, see sky.glsl

void release(dai_renderer *r, dai_sky_image *s) {
    if (!s) return;
    vk_image_destroy(r, &s->picture);
    if (s->sampler) vkDestroySampler(r->dev, s->sampler, nullptr);
    delete s;
}

bool replace(dai_renderer *r, const uint32_t *texels, uint32_t width, uint32_t height, bool shown) {
    dai_sky_image *s = new dai_sky_image();
    ImageSpec spec;
    spec.type = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    spec.format = VK_FORMAT_E5B9G9R9_UFLOAT_PACK32;
    spec.width = width; spec.height = height;
    s->shown = shown;
    s->sampler = vk_smooth_sampler(r, VK_SAMPLER_ADDRESS_MODE_REPEAT);      // it closes behind the viewer
    if (!s->sampler || !vk_image_create(r, spec, &s->picture) ||
        !vk_image_fill(r, spec, s->picture, texels, (size_t)width * height * sizeof(uint32_t))) {
        release(r, s);
        std::snprintf(r->err, sizeof(r->err), "no memory for the sky picture");
        return false;
    }
    vk_sky_bind(r, s->sampler, s->picture.view);
    vk_kept_sky_unbound(r);
    release(r, r->sky_image);
    r->sky_image = s;
    return true;
}

} // namespace

void vk_sky_bind(dai_renderer *r, VkSampler sampler, VkImageView view) {
    const VkDescriptorImageInfo image{ sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
    w.dstBinding = BIND_SKY; w.descriptorCount = 1;
    w.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER; w.pImageInfo = &image;
    vk_frame_sets_write(r, &w, 1);
}

bool vk_sky_init(dai_renderer *r) {
    const uint32_t black = 0;
    return replace(r, &black, 1, 1, false);
}

void vk_sky_destroy(dai_renderer *r) {
    release(r, r->sky_image);
    r->sky_image = nullptr;
}

bool vk_sky_photographed(const dai_renderer *r) { return r->sky_image->shown; }

void vk_sky_uniforms(const dai_renderer *r, FrameUBO *u) {
    if (!r->sky_image->shown) return;
    for (int i = 0; i < 3; ++i) u->sky_picture[i] = r->sky_look[i];
}

extern "C" dai_result dai_render_sky_picture(dai_renderer *r, const uint32_t *rgb9e5, uint32_t width, uint32_t height) {
    if (!r || (rgb9e5 && (!width || !height))) return DAI_ERR_INVALID_ARG;
    if (!rgb9e5 && !r->sky_image->shown) return DAI_OK;
    const bool ok = rgb9e5 ? replace(r, rgb9e5, width, height, true) : vk_sky_init(r);
    return ok ? DAI_OK : DAI_ERR_OUT_OF_MEMORY;
}

extern "C" void dai_render_sky_look(dai_renderer *r, float brightness, float turn, float brightest) {
    if (!r) return;
    r->sky_look[0] = brightness;
    r->sky_look[1] = turn / 360.0f;
    r->sky_look[2] = brightest * brightness;
}
