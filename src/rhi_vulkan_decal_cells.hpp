// Which decals are near a place: the world is cut into cubes, and the cubes are hashed into a
// table of fixed size. Places in the world rather than on the screen, because mirrors and
// screens ask as well; a table rather than a grid, because decals gather in a few rooms of a
// large level and a grid around all of them would have cells the size of those rooms.
#ifndef DAI_RHI_VULKAN_DECAL_CELLS_HPP
#define DAI_RHI_VULKAN_DECAL_CELLS_HPP

#include <cstdint>
#include <vector>

// Mirrors shaders/include/decals.glsl.
struct DecalCells {
    static constexpr float CELL = 0.5f;             // metres
    static const uint32_t BUCKETS = 4096;           // a power of two
    static const uint32_t ENTRIES = 1u << 16;
    static constexpr uint32_t MOST = 255;           // per bucket
    uint32_t buckets[BUCKETS];                      // first entry << 8 | how many
    uint32_t entries[ENTRIES];                      // decals, in the order they lie on each other
};

struct DecalBox {
    float middle[3];
    float axis[3][3];       // of length 1
    float half[3];
};

// Returns how many entries are in use. What does not fit any more is left out.
uint32_t vk_decal_cells_fill(const std::vector<DecalBox> &boxes, DecalCells *out);
uint32_t vk_decal_bucket(int x, int y, int z);

#endif
