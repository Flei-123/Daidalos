// Adds animations to an existing .glb.
#ifndef DAI_MOTION_GLB_APPLY_HPP
#define DAI_MOTION_GLB_APPLY_HPP

#include "../dai_gltf_scene.hpp"

namespace daimotion {

/* Animations of the same name are replaced. `in` and `out` may be the same file. */
bool add_animations(const std::string &in, const std::string &out, const std::vector<daigltf::Animation> &animations,
                    std::string *err);

} // namespace daimotion

#endif
