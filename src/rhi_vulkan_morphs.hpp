// The shapes of faces on the card (include/dai_morph.h, shaders/include/figure.glsl).
#ifndef DAI_RHI_VULKAN_MORPHS_HPP
#define DAI_RHI_VULKAN_MORPHS_HPP

#include "rhi_vulkan_frames.hpp"

#include <array>
#include <vector>

const uint32_t MAX_FACE_WEIGHTS = 16384;        // of a frame: 240 faces with 67 shapes

// What one shape does to one vertex: three halves of a move, three of a turn, then the
// shape in the low and the entries still to come for this vertex in the high 16 bits.
using MorphEntry = std::array<uint32_t, 4>;

struct MorphStore {
    GpuBuffer               card;
    std::vector<MorphEntry> entries;    // what `card` holds
};

bool vk_morphs_init(dai_renderer *r);           // needs the frames
void vk_morphs_destroy(dai_renderer *r);
bool vk_faces_create(dai_renderer *r, FrameSlot *s);
void vk_faces_upload(dai_renderer *r, const FrameSlot &s);

// Another number once a face has moved by what a shadow could show.
uint64_t vk_face_mark(const dai_renderer *r, uint32_t face, uint32_t shapes);

// The same sum on the CPU, for what rays meet. `p` is moved.
void vk_add_shapes(const dai_renderer *r, uint32_t face, float cap, float p[3]);

#endif
