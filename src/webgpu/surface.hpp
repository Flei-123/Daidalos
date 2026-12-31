// The one thing a browser window backend needs from this layer: a surface for a canvas.
#ifndef DAI_WEBGPU_SURFACE_HPP
#define DAI_WEBGPU_SURFACE_HPP

#include <vulkan/vulkan.h>

namespace daiweb {

// `selector` names the canvas as in CSS; VK_NULL_HANDLE if there is none.
VkSurfaceKHR canvas_surface(const char *selector);

} // namespace daiweb

#endif
