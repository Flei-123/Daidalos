// Pictures of the surroundings for smooth surfaces (include/dai_reflection_probes.h).
//
//   rhi_vulkan_reflection_probes.cpp   holds them and hands them to the shaders
//   rhi_vulkan_reflection_take.cpp     draws them, a cube face at a time
//   rhi_vulkan_reflection_filter.cpp   blurs one for every roughness
#ifndef DAI_RHI_VULKAN_REFLECTION_PROBES_HPP
#define DAI_RHI_VULKAN_REFLECTION_PROBES_HPP

#include "rhi_vulkan_image.hpp"

#include "dai_reflection_probes.h"

#include <vector>

// Sharp at level 0, fully rough at the last. More levels would only add ones a
// few texels wide, whose corners show.
const uint32_t kReflectionLevels = 6;
const uint32_t kCubeFaces = 6;
const VkFormat kRawFormat = VK_FORMAT_R16G16B16A16_SFLOAT;

struct ReflectionFilter {
    Image raw;                  // the cube as it was drawn
    uint32_t size = 0;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet set = VK_NULL_HANDLE;
};

struct GpuBox {
    float center[4];
    float axis[3][4];       // w = half the size along it
};

struct dai_probe_pictures {
    Image pictures;                 // one cube per probe, a level per roughness
    GpuBuffer boxes;
    std::vector<GpuBox> shown;      // what `boxes` holds, to know a probe again
    uint32_t size = 0;              // of one face
    VkSampler sampler = VK_NULL_HANDLE;
    uint32_t count = 0;             // probes the shaders may use
    bool capturing = false;
};

// Pictures being drawn into `target`, which is either shown already or waits beside.
struct ReflectionTake {
    dai_probe_pictures *target = nullptr;
    std::vector<dai_reflection_probe> probes;   // in the order of the cubes
    std::vector<uint32_t> wanted;               // cubes to draw
    int rounds = 1;
    uint32_t next = 0;                          // faces drawn so far
    ReflectionFilter filter;
};

ReflectionTake *vk_reflection_take_begin(dai_probe_pictures *target, std::vector<dai_reflection_probe> probes,
                                         std::vector<uint32_t> wanted, int rounds);
// Draws the next face, and blurs the cube after its sixth.
dai_result vk_reflection_take_face(dai_renderer *r, ReflectionTake *take, const dai_render_instance *inst,
                                   uint32_t inst_count);
bool vk_reflection_take_done(const ReflectionTake *take);
void vk_reflection_take_destroy(dai_renderer *r, ReflectionTake *take);

bool vk_reflection_filter_ensure(dai_renderer *r);         // the pipeline all filters share
void vk_reflection_filter_shared_destroy(dai_renderer *r);
bool vk_reflection_filter_create(dai_renderer *r, uint32_t size, ReflectionFilter *out);
void vk_reflection_filter_destroy(dai_renderer *r, ReflectionFilter *f);
// From the six drawn faces, level 0 of `raw` in GENERAL, to cube number `index`
// of `pictures`.
bool vk_reflection_filter_run(dai_renderer *r, const ReflectionFilter &f, const Image &pictures, uint32_t index);

#endif
