// Hooks of the screen space effects (include/dai_effects.h) into one frame.
//
//   vk_effects_prepare      decides what runs and creates what it needs
//   scene pass              keeps depth
//   vk_effects_record       occlusion, shafts, lens, motion blur -> still linear light
//   vk_bloom_record         the glow of bright light, for the tone mapping
//   vk_antialias_record     tone map off screen, smooth edges, keep history
//   vk_effects_finish       depth is an attachment again
//   output pass             shows the result, then lines and UI
#ifndef DAI_RHI_VULKAN_EFFECTS_HPP
#define DAI_RHI_VULKAN_EFFECTS_HPP

#include "rhi_vulkan.hpp"

struct MovingThings;

const VkFormat WAYS_FORMAT = VK_FORMAT_R16G16_SFLOAT;

enum EffectPass { PASS_OCCLUSION, PASS_OCCLUSION_BLUR, PASS_SURFACE, PASS_LENS, PASS_FXAA, PASS_TEMPORAL,
                  PASS_TEMPORAL_RAYS, PASS_BLOOM_DOWN, PASS_BLOOM_UP, PASS_SHAFTS, PASS_SHAFTS_BLUR,
                  PASS_SURFACE_AIR, PASS_SHAFTS_AIR,                   // the same with SCENE_AIR
                  PASS_GATHER_FIRST, PASS_GATHER,                      // starts a sum, adds to it
                  PASS_SPREAD_FIRST, PASS_SPREAD, PASS_DENOISE_GUIDE, PASS_DENOISE,   // rhi_vulkan_denoise.cpp
                  PASS_MOTION_CAMERA, PASS_MOTION_TILES, PASS_MOTION_AROUND, PASS_MOTION_SMEAR, PASS_COUNT };

// Each level is half the one before. Six reach across a third of the picture.
const uint32_t kBloomLevels = 6;
// One per pass, one for each step of the bloom, which repeats two of them, and one
// for the second round of the denoiser.
const uint32_t kSecondDenoiseSlot = PASS_COUNT + 2 * kBloomLevels - 1;
const uint32_t kEffectSlots = kSecondDenoiseSlot + 1;

// Push constants of all of them; `settings` and `light` mean what the shader
// of the pass says.
struct EffectPush {
    float view[4];
    float settings[4];
    float light[4];
};

struct dai_scene_effects {
    Image depth;                    // resolved; unused without multisampling
    Image occlusion_raw, occlusion; // half size
    Image shafts_raw, shafts;       // half size
    Image ways;                     // how far each pixel has moved (rhi_vulkan_motion.cpp)
    Image tile_ways, near_ways;     // the longest in each tile, and around it
    Image scene;                    // the HDR image the passes swap with r->hdr
    Image sum;                      // of the frames that make one picture (rhi_vulkan_gather.cpp)
    Image roots, guide, calmed, calm;   // its denoiser (rhi_vulkan_denoise.cpp)
    Image picture;                  // tone mapped, before edge smoothing
    Image bloom_down[kBloomLevels], bloom_up[kBloomLevels - 1];
    Image history[2];               // smoothed pictures, this frame's and the last

    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet sets[FRAMES_IN_FLIGHT][kEffectSlots] = {};
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipes[PASS_COUNT] = {};
    ScenePipeline *moving_things = nullptr;

    Mat4 last_view{}, last_proj{};  // the camera the history belongs to
    float last_eye[3] = {};
    uint32_t averaged = 0;          // how many frames are in it
    bool history_valid = false;     // written by the frame before this one
    uint32_t newest = 0;            // index of the last written history
    float shift[2] = {};            // of this frame's camera, in pixels
};

// Fills r->active. False when something could not be created; the effects
// are then switched off and the frame is drawn without them.
bool vk_effects_prepare(dai_renderer *r);
// The pipelines even while nothing needs them yet: steam or a dive would build them in play.
bool vk_effects_ensure(dai_renderer *r);
void vk_effects_free_targets(dai_renderer *r);   // before every resize
void vk_effects_destroy(dai_renderer *r);

// The scene's depth, readable from vk_effects_record to vk_effects_finish.
VkImageView vk_effects_depth(const dai_renderer *r);
bool vk_effects_need_depth(const dai_renderer *r);

// The lit scene after all linear light effects, ready to sample.
const Image *vk_effects_record(dai_renderer *r, const MovingThings &moving);
void vk_effects_finish(dai_renderer *r);

// ---- src/rhi_vulkan_bloom.cpp ----------------------------------------------
bool vk_bloom_ensure(dai_renderer *r);
// Half the size of the frame, or null when it is off. `scene` is linear light.
const Image *vk_bloom_record(dai_renderer *r, const Image &scene);

// ---- src/rhi_vulkan_antialias.cpp ------------------------------------------
// Whether this frame is averaged with the ones before it. Its samples then come
// one after the other, and the targets need no multisampling.
bool vk_antialias_averages(const dai_renderer *r);
// Moves what is seen by so many pixels, or parts of one.
void vk_shift_picture(const dai_renderer *r, const float pixels[2], Mat4 *proj);
// Shifts the first view's camera by part of a pixel. Returns the way from this
// frame's clip space to that of the last one.
Mat4 vk_antialias_camera(dai_renderer *r, const Mat4 &view, Mat4 *proj);
// Which of the noise patterns this frame uses: they change only while they are averaged.
float vk_antialias_noise(const dai_renderer *r);
// The next picture has nothing to do with the last one.
void vk_antialias_cut(dai_renderer *r);
// Whether the last frame can still be improved by another one of the same scene.
bool vk_antialias_unfinished(const dai_renderer *r);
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
    bool adds = false;      // to what the target holds, which its pipeline has to blend with
};
void vk_effect_run(dai_renderer *r, EffectRun run);
// The pixels of a view for a pass that draws at 1 / `divisor` of the size; `rect`
// gets the view in full pixels.
VkRect2D vk_effect_area(const dai_renderer *r, int view, uint32_t divisor, float rect[4]);

#endif
