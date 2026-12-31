// The terrain's hooks into one frame.
#ifndef DAI_RHI_VULKAN_TERRAIN_HPP
#define DAI_RHI_VULKAN_TERRAIN_HPP

#include "rhi_vulkan.hpp"

enum class TerrainView { Shadow = 0, Camera, Reflection };

// Chooses levels of detail for every view of this frame and uploads them.
// `reflection` is null when no mirrored view is rendered.
bool vk_terrain_make_pipelines(dai_renderer *r);     // true without a terrain
bool vk_terrain_prepare(dai_renderer *r, const Mat4 &camera, const Mat4 *reflection);
// Records the terrain into the open rendering pass. `shadow_view` is
// the depth pass being filled (DAI_SHADOW_VIEWS), negative for colour passes.
void vk_terrain_draw(dai_renderer *r, TerrainView view, int shadow_view, uint32_t ubo_offset);
// Changes whenever what the terrain casts changes; 0 = no terrain.
uint64_t vk_terrain_signature(const dai_renderer *r);
void vk_terrain_statistics(const dai_renderer *r, uint32_t *draws, uint32_t *triangles);
// The host destroyed a texture a layer may be using.
void vk_terrain_forget_texture(dai_renderer *r, dai_texture tex);
void vk_terrain_destroy(dai_renderer *r);
// What another pass needs to know about the ground: the water reads the lake
// bed, and reflects the terrain without rendering it again.
struct TerrainFootprint {
    float origin_x, origin_z, spacing;
    float low, span;               // world height = low + texel * span
    uint32_t samples;
    dai_texture height, weights;
    float layer[DAI_TERRAIN_LAYERS][4];     // mean colour with its picture, roughness
};
// Rock, growth and snow (src/rhi_vulkan_ground.cpp). Mirrors the end of the Terrain
// block in shaders/include/terrain.glsl.
struct GroundValues { float rock[4], growth[4], snow[4], snow_line[4]; };
bool vk_ground_detailed(const dai_renderer *r);
GroundValues vk_ground_values(const dai_renderer *r);
bool vk_terrain_footprint(const dai_renderer *r, TerrainFootprint *out);

#endif
