// Scattered copies (include/dai_scatter.h) for the draw list of a frame.
#ifndef DAI_RHI_VULKAN_SCATTER_HPP
#define DAI_RHI_VULKAN_SCATTER_HPP

#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_lod.hpp"

struct dai_scatters;

// Copies that become one draw call: one part of one scatter in one mesh.
struct ScatterBatch {
    uint32_t scatter, part, mesh;
    bool behind;                    // moved away from the sun, see Scatter::shadow_shift()
    bool fading;                    // then each copy has its share in `patterns`
    std::vector<uint32_t> places;
    std::vector<uint32_t> patterns; // PatternShare::flags()
    std::vector<uint8_t> views;     // of a far part that turns to the eye: which it shows
};
struct ScatterPick {
    std::vector<ScatterBatch> batches;
    uint32_t instances = 0;         // room they need in the instance buffer
};

enum class ScatterView {
    Camera,         // what the picture shows
    Mirror,         // what the water shows: waves hide the difference to coarser levels
    Sun,            // casters, also those between the sun and its box
    Lamp            // casters inside the view
};

// `rule`: how fine this view shows things.
ScatterPick vk_scatter_pick(dai_renderer *r, ScatterView view, const ViewVolume &volume, const LodRule &rule);
// The picture's own pick, which the statistics are about.
ScatterPick vk_scatter_pick_seen(dai_renderer *r, const ViewVolume &volume);
// Writes the instances behind `*written`, one range per batch. `hash` learns
// what was drawn, for the cached shadow maps.
void vk_scatter_append(dai_renderer *r, const ScatterPick &pick, std::vector<DrawRange> *ranges, uint32_t *written,
                       uint64_t *hash = nullptr);
void vk_scatter_destroy(dai_renderer *r);

#endif
