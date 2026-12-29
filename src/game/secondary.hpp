// Secondary motion of posed models: chains swing and the spine leans, stepped with
// the game's fixed tick and laid on whenever the model is drawn.
#pragma once

#include "dai_gltf.h"
#include "dai_vecmath.hpp"
#include "face/game_faces.hpp"
#include "staging.hpp"

#include <vector>

namespace daigame {

struct ScenePose;

// The local transforms a posed node shows this tick, before anything swings,
// and where it stands. false: nothing to show. In game_poses.cpp.
bool tick_pose(dai_node node, const ScenePose &pose, dai_model **model, Stand *stand, std::vector<float> *trs);

void update_secondary(double dt);
bool has_secondary(dai_node node);
void lay_secondary(dai_node node, std::vector<float> *trs);
// A blow, m/s in the world. false: nothing on the node gives way.
bool push_body(dai_node node, dai_vec3 velocity);

}  // namespace daigame
