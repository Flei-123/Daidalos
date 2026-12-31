// What a scene document names to be drawn with: kept when the run moves on to it
// (scene_resources.cpp) and announced while it loads (loading.cpp).
#ifndef DAI_GAME_SCENE_NAMES_HPP
#define DAI_GAME_SCENE_NAMES_HPP

#include "dai_doc.h"

#include <set>
#include <string>

namespace daigame {

struct Named {
    std::set<std::string> models;       // VFS paths of the model files
    std::set<std::string> materials;    // .daimat, as nodes and models ask for them
};

// Of the nodes and of the parts they anchor.
Named named_by(const dai_doc *scene);

}  // namespace daigame

#endif
