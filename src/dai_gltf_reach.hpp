// How far the skin of each joint reaches: from it the box of a pose is known without
// moving a single vertex. Caller: dai_gltf.cpp (dai_model_pose_bounds).
#ifndef DAI_GLTF_REACH_HPP
#define DAI_GLTF_REACH_HPP

#include "dai_render.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace daigltf {

struct Reach {
    float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };

    bool empty() const { return lo[0] > hi[0]; }
    void take_in(float x, float y, float z) {
        const float p[3] = { x, y, z };
        for (int k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], p[k]);
            hi[k] = std::max(hi[k], p[k]);
        }
    }
    void take_in(const Reach &other) {
        if (other.empty()) return;
        take_in(other.lo[0], other.lo[1], other.lo[2]);
        take_in(other.hi[0], other.hi[1], other.hi[2]);
    }
};

// One box per joint of the skin, in the space the mesh was made in, around the vertices
// that follow this joint more than any other. Empty for a mesh without a skin.
inline std::vector<Reach> reach_of(const std::vector<dai_vertex> &vertices) {
    std::vector<Reach> joints;
    for (const dai_vertex &v : vertices) {
        const size_t strongest = (size_t)(std::max_element(v.weights, v.weights + 4) - v.weights);
        if (v.weights[strongest] <= 0) continue;
        const size_t joint = v.joints[strongest];
        if (joint >= joints.size()) joints.resize(joint + 1);
        joints[joint].take_in(v.position.x, v.position.y, v.position.z);
    }
    return joints;
}

// All of them with each joint at its matrix, column major as for skinning.
inline Reach posed(const std::vector<Reach> &joints, const float *matrices) {
    Reach out;
    for (size_t j = 0; j < joints.size(); ++j) {
        if (joints[j].empty()) continue;
        const float *m = matrices + j * 16;
        for (int corner = 0; corner < 8; ++corner) {
            const float x = corner & 1 ? joints[j].hi[0] : joints[j].lo[0];
            const float y = corner & 2 ? joints[j].hi[1] : joints[j].lo[1];
            const float z = corner & 4 ? joints[j].hi[2] : joints[j].lo[2];
            out.take_in(m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13],
                        m[2] * x + m[6] * y + m[10] * z + m[14]);
        }
    }
    return out;
}

}  // namespace daigltf

#endif
