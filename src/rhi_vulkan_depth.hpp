// The one depth convention of the renderer: reversed, 1 at the near plane and 0 at
// the far one, in every depth picture (scene, mirrors, shadow and rain maps).
// Depth is a float: reversed, its fine steps lie in the distance, where a
// perspective has crowded everything together. shaders/include/depth.glsl says the same.

#pragma once

#include <vulkan/vulkan.h>

const float DAI_DEPTH_CLEAR = 0.0f;         // the far plane: nothing drawn yet
const VkCompareOp DAI_DEPTH_NEARER = VK_COMPARE_OP_GREATER;
const VkCompareOp DAI_DEPTH_NEARER_OR_EQUAL = VK_COMPARE_OP_GREATER_OR_EQUAL;
