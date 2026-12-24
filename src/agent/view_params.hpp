// Where a picture is taken from and how big it is, for every command that draws.
#ifndef DAI_AGENT_VIEW_PARAMS_HPP
#define DAI_AGENT_VIEW_PARAMS_HPP

#include "session.hpp"

#include <vector>

namespace daiagent {

// camera, eye, target, fov, width, height
std::vector<Param> view_params();
// The named camera with eye/target/fov on top. Resolve it for every picture,
// so a camera that moves is followed.
Result pick_camera(const Args &args, daigame::Camera *out);
// Resizes the running session's renderer to width/height, `width`x`height`
// when the call names none.
Result size_picture(const Args &args, int width, int height);

}  // namespace daiagent

#endif
