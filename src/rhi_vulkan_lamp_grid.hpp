// Which lamps reach where: a grid laid over the ground around all of them, so that a
// surface looks only at those of its cell. Places in the world rather than on the screen,
// because mirrors, rays and particles ask as well.
#ifndef DAI_RHI_VULKAN_LAMP_GRID_HPP
#define DAI_RHI_VULKAN_LAMP_GRID_HPP

#include "rhi_vulkan.hpp"

// Before the lamps in their buffer, see shaders/include/lamps.glsl.
struct LampGrid {
    static const uint32_t SIDE = 32, WORDS = DAI_MAX_LIGHTS / 32;
    float corner[2];                    // x and z of the first cell
    float per_metre[2];                 // cells
    uint32_t reached_by[SIDE * SIDE][WORDS];  // a bit per lamp, row after row along x
};
static_assert(sizeof(LampGrid) % 16 == 0, "the lamps behind it begin at a multiple of 16");

void vk_lamp_grid_fill(const GpuLight *lamps, uint32_t count, LampGrid *out);

#endif
