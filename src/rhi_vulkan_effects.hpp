// Hooks of the screen space effects (include/dai_effects.h) into one frame.
//
//   vk_effects_prepare      decides what runs and creates what it needs
//   scene pass              keeps depth, and fills the surface target if asked
//   vk_effects_record       occlusion, reflections, lens -> still linear light
//   vk_antialias_record     tone map off screen, smooth edges, keep history
//   output pass             shows the result, then lines and UI
#ifndef DAI_RHI_VULKAN_EFFECTS_HPP
#define DAI_RHI_VULKAN_EFFECTS_HPP

#include "rhi_vulkan.hpp"

enum EffectPass { PASS_OCCLUSION, PASS_OCCLUSION_BLUR, PASS_SURFACE, PASS_LENS, PASS_ANTIALIAS, PASS_COUNT };

// Push constants of all of them; `settings` and `light` mean what the shader
// of the pass says.
struct EffectPush {
    float view[4];
    float settings[4];
    float light[4];
};

struct dai_scene_effects {
    Image depth;                    // resolved; unused without multisampling
    Image surface, surface_ms;      // normal and reflectance of the scene pass
    Image occlusion_raw, occlusion; // half size
    Image scene;                    // the HDR image the passes swap with r->hdr
    Image picture;                  // tone mapped, before edge smoothing
    Image history[2];               // smoothed pictures, this frame's and the last

    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet sets[PASS_COUNT] = {};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipes[PASS_COUNT] = {};

    Mat4 resting_viewproj{};        // the camera the history belongs to
    uint32_t resting_frames = 0;    // how many frames it has not moved
    bool history_valid = false;     // written by the frame before this one
    uint32_t newest = 0;            // index of the last written history
};

// Fills r->active. False when something could not be created; the effects
// are then switched off and the frame is drawn without them.
bool vk_effects_prepare(dai_renderer *r);
void vk_effects_free_targets(dai_renderer *r);   // before every resize
void vk_effects_destroy(dai_renderer *r);

bool vk_effects_need_depth(const dai_renderer *r);
bool vk_effects_need_surface(const dai_renderer *r);

// The lit scene after all linear light effects, ready to sample.
const Image *vk_effects_record(dai_renderer *r);

// ---- src/rhi_vulkan_antialias.cpp ------------------------------------------
// Pictures averaged while the camera rests. Enough for a clean edge; more only
// makes a changing light trail.
const uint32_t kHistoryFrames = 16;
// Shifts the camera by part of a pixel while it rests.
void vk_antialias_jitter(dai_renderer *r, Mat4 *viewproj);
// The smoothed, tone mapped picture, or null when edge smoothing is off.
const Image *vk_antialias_record(dai_renderer *r, const Image &scene);

// Runs one pass over every world view. `inputs` become bindings 0..3; missing
// ones are filled with the default texture. `divisor` is 2 for half size.
struct EffectRun {
    EffectPass pass;
    const Image *target;
    VkImageView inputs[4] = {};
    EffectPush push{};
    uint32_t divisor = 1;
};
void vk_effect_run(dai_renderer *r, EffectRun run);

#endif
