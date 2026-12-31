// The faces of a scene (docs/PEOPLE.md): the "face" fields of a node, on its model.
#ifndef DAI_GAME_FACES_HPP
#define DAI_GAME_FACES_HPP

#include "../../face/play.hpp"

#include "dai_doc.h"

#include <vector>

namespace daigame {

// Which nodes show a model with a face, until the document or the models change.
struct FaceNodes {
    const dai_doc *doc = nullptr;
    uint64_t revision = 0;
    size_t models = 0;
    std::vector<dai_node> nodes;
};

using ModelOf = dai_model *(*)(const dai_node_desc &record);

// A person without a clip still stands there blinking: gives every such node a pose.
void pose_faces(ModelOf model_of);
// Once per tick: what every face looks at now.
void update_gazes(ModelOf model_of);

struct Stand {
    dai_vec3 position{};
    dai_quat rotation{ 0, 0, 0, 1 };
    float scale = 1;
};

// The weights of a node's face at `moment`: its clip and what its fields add. Turns the head
// and the eyes in `trs`, the pose of the figure.
std::vector<float> play_face(dai_node node, const dai_node_desc &r, dai_model *model, int clip, float seconds,
                             const Stand &stand, double moment, std::vector<float> *trs);

}  // namespace daigame

#endif
