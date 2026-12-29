// Water seen from inside and the water of rooms (include/dai_underwater.h): one
// pass over the lit scene, only in frames where water can be seen that way.
#ifndef DAI_RHI_VULKAN_UNDERWATER_HPP
#define DAI_RHI_VULKAN_UNDERWATER_HPP

#include "rhi_vulkan.hpp"
#include "rhi_vulkan_image.hpp"

// Whether this frame needs the pass: an eye near or below water, or a room with
// water. It then also needs the scene's depth.
bool vk_underwater_active(const dai_renderer *r);
// Creates what the pass needs and uploads this frame's values; outside of any
// pass, after the scene has been drawn. false: the pass is left out.
bool vk_underwater_prepare(dai_renderer *r);
bool vk_underwater_ensure(dai_renderer *r);     // its pipeline, before anyone dives
// `from` with the water over it into `to`, which is ready to sample afterwards.
void vk_underwater_run(dai_renderer *r, const Image &from, const Image &to);
// The boxes of the rooms for the surface of the open water, which ends at them
// (shaders/include/water_rooms.glsl). Returns how many.
int vk_underwater_rooms(const dai_renderer *r, float lo[][4], float hi[][4]);
void vk_underwater_destroy(dai_renderer *r);

#endif
