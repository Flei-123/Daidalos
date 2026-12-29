// Glass that bends light reads the scene behind it: the frame stops, copies its picture and
// goes on (rhi_vulkan_frame.cpp). Thin, smooth panes are blended and need none of this, and
// a frame without bending glass does not pay for it.
#ifndef DAI_RHI_VULKAN_GLASS_HPP
#define DAI_RHI_VULKAN_GLASS_HPP

#include "rhi_vulkan_frame.hpp"

// Rougher than that, glass shows no clear picture any more. Mirrors shaders/include/behind_glass.glsl.
const float CLEAR_ROUGHNESS = 0.1f;

bool vk_glass_init(dai_renderer *r);            // the layout of set 3
void vk_glass_free_targets(dai_renderer *r);    // before every resize
void vk_glass_destroy(dai_renderer *r);

// Creates what the glass of this frame needs; without memory for it all glass is thin.
bool vk_glass_prepare(dai_renderer *r, DrawList *draws);
// Set 3. Without `pictures` nothing is behind anything.
void vk_glass_bind(dai_renderer *r, bool pictures);

// Between two passes of the scene. The first time of a frame brings the depth along.
// `changed`: what was drawn since the last picture, all of it the first time.
void vk_glass_take_picture(dai_renderer *r, bool first, const VkRect2D &changed);
void vk_glass_finish(dai_renderer *r);          // the scene's depth is an attachment again
// Where the pass before the glass leaves the depth without multisampling.
const Image &vk_glass_solid_depth(const dai_renderer *r);
// What bending glass is tested against and writes: near glass hides its own far side, but
// effects and particles go on seeing the depth of what is solid.
const Image &vk_glass_own_depth(const dai_renderer *r);

// ---- src/rhi_vulkan_glass_order.cpp ----------------------------------------
bool vk_is_glass(const dai_renderer *r, uint32_t material);
// How near it comes to the eye, then how near its middle is: honey in a jar is farther than the
// jar wherever their origins are.
std::pair<float, float> vk_glass_distance(const dai_renderer *r, const dai_render_instance &in);
bool vk_glass_bends(const dai_renderer *r, const dai_render_instance &in);
bool vk_glass_worn(const dai_renderer *r, const dai_render_instance &in);       // cracks or drops
// Reads the smaller levels of the picture behind it: frosted glass, and the lines of cracks.
bool vk_glass_blurs(const dai_renderer *r, const dai_render_instance &in);
// For glass sorted from far to near: which of it stands in front of other glass on the
// screen, and has to be drawn over a new picture that shows that as well.
std::vector<bool> vk_glass_new_pictures(const dai_renderer *r, const dai_render_instance *inst,
                                        const std::vector<uint32_t> &order, const Mat4 &viewproj);
// The pixels a pane may touch, and those of two.
VkRect2D vk_glass_area(const dai_renderer *r, const dai_render_instance &in, const Mat4 &viewproj);
VkRect2D vk_glass_both(const VkRect2D &a, const VkRect2D &b);

// ---- src/rhi_vulkan_scene_targets.cpp --------------------------------------
// Begins the pass the scene is drawn in. `goes_on`: bending glass comes after it.
void vk_scene_targets_open(dai_renderer *r, bool goes_on);
// Goes on within `area`: loading and resolving all of it for a small pane is what costs.
void vk_scene_targets_reopen(dai_renderer *r, const VkRect2D &area);

#endif
