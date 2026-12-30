// Depth is reversed everywhere (src/rhi_vulkan_depth.hpp): larger is nearer.

#ifndef DEPTH_GLSL
#define DEPTH_GLSL

const float NEAR_DEPTH = 1.0;
const float FAR_DEPTH = 0.0;        // the far plane, and where nothing was drawn

bool no_surface(float depth) { return depth <= FAR_DEPTH; }

#endif
