// Hooks of the screen space effects (include/dai_effects.h) into one frame.
//
//   vk_effects_prepare      decides what runs and creates what it needs
//   scene pass              keeps depth, and fills the surface target if asked
//   vk_effects_record       occlusion, reflections, lens -> still linear light
//   vk_bloom_record         the glow of bright light, for the tone mapping
//   vk_antialias_record     tone map off screen, smooth edges, keep history
//   vk_effects_finish       depth is an attachment again
//   output pass             shows the result, then lines and UI
#ifndef DAI_RHI_VULKAN_EFFECTS_HPP
#define DAI_RHI_VULKAN_EFFECTS_HPP

#include "rhi_vulkan.hpp"

enum EffectPass { PASS_OCCLUSION, PASS_OCCLUSION_BLUR, PASS_SURFACE, PASS_LENS, PASS_ANTIALIAS, PASS_BLOOM_DOWN, PASS_BLOOM_UP,
                  PASS_SHAFTS, PASS_SHAFTS_BLUR, PASS_COUNT };

// Each level is half the one before. Six reach across a third of the picture.
const uint32_t kBloomLevels = 6;
// One per pass, and one for each step of the bloom, which repeats two of them.
const uint32_t kEffectSlots = PASS_COUNT + 2 * kBloomLevels - 1;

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
    Image shafts_raw, shafts;       // half size
    Image scene;                    // the HDR image the passes swap with r->hdr
    Image picture;                  // tone mapped, before edge smoothing
    Image bloom_down[kBloomLevels], bloom_up[kBloomLevels - 1];
    Image history[2];               // smoothed pictures, this frame's and the last

    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet sets[FRAMES_IN_FLIGHT][kEffectSlots] = {};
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

// The scene's depth, readable from vk_effects_record to vk_effects_finish.
VkImageView vk_effects_depth(const dai_renderer *r);
bool vk_effects_need_depth(const dai_renderer *r);
bool vk_effects_need_surface(const dai_renderer *r);

// The lit scene after all linear light effects, ready to sample.
const Image *vk_effects_record(dai_renderer *r);
void vk_effects_finish(dai_renderer *r);

// ---- src/rhi_vulkan_bloom.cpp ----------------------------------------------
bool vk_bloom_ensure(dai_renderer *r);
// Half the size of the frame, or null when it is off. `scene` is linear light.
const Image *vk_bloom_record(dai_renderer *r, const Image &scene);

// ---- src/rhi_vulkan_antialias.cpp ------------------------------------------
// Pictures averaged while the camera rests. Enough for a clean edge; more only
// makes a changing light trail.
const uint32_t kHistoryFrames = 16;
// Shifts the camera by part of a pixel while it rests.
void vk_antialias_jitter(dai_renderer *r, Mat4 *viewproj);
// The smoothed, tone mapped picture, or null when edge smoothing is off.
const Image *vk_antialias_record(dai_renderer *r, const LitPicture &lit);

// Runs one pass over every world view. `inputs` become bindings 0..4; missing
// ones are filled with the default texture. `divisor` is 2 for half size. A pass
// that runs more than once in a frame needs a `slot` for each run.
struct EffectRun {
    EffectPass pass;
    const Image *target;
    VkImageView inputs[5] = {};
    EffectPush push{};
    uint32_t divisor = 1;
    uint32_t slot = pass;
};
void vk_effect_run(dai_renderer *r, EffectRun run);

#endif
