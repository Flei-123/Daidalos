// The waves of dai_render_sea() on the card: two pictures per tile and the grid that
// they move. The surface itself is drawn by src/rhi_vulkan_water.cpp.
#ifndef DAI_RHI_VULKAN_SEA_HPP
#define DAI_RHI_VULKAN_SEA_HPP

#include "rhi_vulkan.hpp"

#include "dai_sea.h"

// Mirrors the last part of the Water block in shaders/include/water.glsl.
struct SeaValues {
    float sea[4];                       // height, foam, 1 / calm depth, share of the mirrored pass
    float tile[DAI_SEA_TILES][4];       // cosine and sine of its turn, 1 / metres, points per metre
};

// Push constants of the sea's vertex stage.
struct SeaLevel { float corner_x, corner_z, cell, unused; };

// Pictures and grid; before the frame begins, so what they upload is there in time.
bool vk_sea_make(dai_renderer *r);
bool vk_sea_active(const dai_renderer *r);
void vk_sea_values(const dai_renderer *r, SeaValues *out);
// The newest waves into the pictures, outside of any pass.
void vk_sea_record(dai_renderer *r);
VkImageView vk_sea_moved(const dai_renderer *r);
VkImageView vk_sea_slopes(const dai_renderer *r);
// Draws rings around the eye as far as `reach`; pipeline and sets are bound.
void vk_sea_draw(dai_renderer *r, VkPipelineLayout layout, const float eye[3], float height_above, float reach);
void vk_sea_destroy(dai_renderer *r);

// Share of the mirrored pass in what the water shows: a mirror held level is wrong
// between waves as high as a man, and 0 saves drawing the scene twice.
float vk_sea_mirror_share(const dai_renderer *r);

#endif
