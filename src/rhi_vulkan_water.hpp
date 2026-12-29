// The water's hooks into one frame.
#ifndef DAI_RHI_VULKAN_WATER_HPP
#define DAI_RHI_VULKAN_WATER_HPP

#include "rhi_vulkan.hpp"

struct Reflection;

// Creates what the surface needs on first use; before the frame begins.
bool vk_water_make(dai_renderer *r);
// Writes this frame's values. `mirror` is the reflected camera, null when nothing is
// mirrored. Only after vk_water_make() said true.
void vk_water_prepare(dai_renderer *r, const Reflection *mirror);
// Records the surface into the open scene pass, after the opaque geometry. `mirrored`:
// there is a mirrored pass to show; a level surface without it has two scrolling maps
// and the sky.
void vk_water_draw(dai_renderer *r, int view, bool mirrored);
void vk_water_destroy(dai_renderer *r);

// ---- planar reflection (src/rhi_vulkan_reflection.cpp) ---------------------

struct Reflection {
    Mat4 view, viewproj;   // the first camera mirrored about the water plane
    // Without the water clip plane: that plane bends the far plane so far that
    // view rays cannot be rebuilt from `viewproj`, which the sky needs.
    Mat4 ray_viewproj;
    float eye[3];
    float lines;           // of its picture, for each one of the camera's
};
// False when no mirrored pass is wanted: quality below HIGH, no water, waves too high
// for a mirror, or the camera is under the surface.
bool vk_reflection_camera(const dai_renderer *r, float aspect, Reflection *out);
// Whether this frame can show what the one before it has mirrored: `camera` becomes the
// one that looked at that, and no pass is needed.
bool vk_reflection_again(const dai_renderer *r, Reflection *camera);
// Where the view lies in the mirrored picture: corner and size, 0..1.
void vk_reflection_pane(const dai_renderer *r, float *out);
// Opens the mirrored pass (half resolution, up to all of it at ULTRA) with its viewport
// set, and closes it again leaving the result ready to sample.
bool vk_reflection_begin(dai_renderer *r, const Reflection &camera);
void vk_reflection_end(dai_renderer *r);
VkImageView vk_reflection_view(const dai_renderer *r);   // null before the first pass
VkImageView vk_reflection_depth(const dai_renderer *r);
void vk_reflection_destroy(dai_renderer *r);             // also on resize

#endif
