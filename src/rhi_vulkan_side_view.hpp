// The scene as a second camera sees it, on a display in the scene itself.
#ifndef DAI_RHI_VULKAN_SIDE_VIEW_HPP
#define DAI_RHI_VULKAN_SIDE_VIEW_HPP

#include "rhi_vulkan.hpp"

void vk_side_view_destroy(dai_renderer *r);
// In place of the output pass of a frame that is a side view: from the lit scene to
// its displays.
void vk_side_view_record(dai_renderer *r);

#endif
