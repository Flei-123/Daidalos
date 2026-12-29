// Pictures out of the renderer: dai_render_readback*() and the image files.
#ifndef DAI_RHI_VULKAN_READBACK_HPP
#define DAI_RHI_VULKAN_READBACK_HPP

#include "rhi_vulkan.hpp"

void vk_readbacks_destroy(dai_renderer *r);     // no frame may be in flight

#endif
