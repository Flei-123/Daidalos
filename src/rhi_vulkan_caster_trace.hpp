// What a shadow view was drawn from, so that its map is kept while nothing in it
// moved far enough to show.
#ifndef DAI_RHI_VULKAN_CASTER_TRACE_HPP
#define DAI_RHI_VULKAN_CASTER_TRACE_HPP

#include "dai_render.h"

#include <cstdint>
#include <vector>

struct CasterPose {
    dai_vec3 at;
    dai_quat turn;
    dai_vec3 scale;
    float radius;
};

struct BonePose {
    float matrix[16];
    float reach, scale;     // metres from the origin of its model, and what the instance makes of one
};

struct CasterTrace {
    uint64_t exact = 0;             // of all that has to be the same: which meshes, which holes
    std::vector<CasterPose> poses;  // of the placed instances, in the order they are drawn
    std::vector<BonePose> bones;    // of all of them
};

// `joints`: the matrices of all characters, `joint_floats` numbers. `face`: vk_face_mark().
void vk_trace_caster(CasterTrace *trace, const dai_render_instance &in, uint32_t mesh_version, float radius, const float *joints,
                     size_t joint_floats, uint64_t face = 0);
// Has no point of any caster moved farther than `slack` metres?
bool vk_same_casters(const CasterTrace &drawn, const CasterTrace &now, float slack);

#endif
