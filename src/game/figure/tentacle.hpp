// Tentacles (kit.tentacle): a joint chain of a skinned node that idles, reaches, wraps and
// draws back. Stepped with the ticks in the world; the joints are turned when drawn.
#pragma once

#include "figure/rig.hpp"
#include "figure/tentacle.hpp"

#include "dai_doc.h"
#include "dai_gltf.h"

#include <map>
#include <string>
#include <vector>

namespace daigame {

struct Tentacle {
    const dai_model *model = nullptr;       // what `skeleton` and `chain` were read from
    std::string prefix;
    daifigure::Skeleton skeleton;
    std::vector<int> chain;                 // nodes of the joints, root to tip
    daifigure::ChainShape shape;            // m, at the node's scale
    daifigure::TentacleState state;
};

using Tentacles = std::map<dai_node, Tentacle>;

// Reads the joints `prefix`0, `prefix`1, ... of the node's model. false: fewer than two.
bool build_tentacle(dai_model *model, const std::string &prefix, float scale, float root_radius, float tip_radius,
                    Tentacle *out);

// Where the chain grows from with the node standing like this.
daifigure::Base tentacle_base(const Tentacle &tentacle, dai_vec3 position, dai_quat rotation, float scale);

// The rest pose with the chain laid along the tentacle's points.
void tentacle_pose(dai_model *model, const Tentacle &tentacle, dai_quat rotation, std::vector<float> *trs);

}  // namespace daigame
