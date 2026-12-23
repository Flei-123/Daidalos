// The terrain's hooks into one frame.
#ifndef DAI_RHI_VULKAN_TERRAIN_HPP
#define DAI_RHI_VULKAN_TERRAIN_HPP

#include "rhi_vulkan.hpp"

enum class TerrainView { Shadow = 0, Camera, Reflection };

// Chooses levels of detail for every view of this frame and uploads them.
// `reflection` is null when no mirrored view is rendered.
bool vk_terrain_prepare(dai_renderer *r, const Mat4 &camera, const Mat4 *reflection);
// Records the terrain into the open rendering pass. `cascade` is the shadow
// cascade being filled, negative for colour passes.
void vk_terrain_draw(dai_renderer *r, TerrainView view, int cascade, uint32_t ubo_offset);
// Changes whenever what the terrain casts changes; 0 = no terrain.
uint64_t vk_terrain_signature(const dai_renderer *r);
void vk_terrain_statistics(const dai_renderer *r, uint32_t *draws, uint32_t *triangles);
// The host destroyed a texture a layer may be using.
void vk_terrain_forget_texture(dai_renderer *r, dai_texture tex);
void vk_terrain_destroy(dai_renderer *r);
// The height texture, for passes that need the lake bed. 0 without terrain.
struct TerrainFootprint { float origin_x, origin_z, size, low, span; dai_texture height; };
bool vk_terrain_footprint(const dai_renderer *r, TerrainFootprint *out);

#endif
