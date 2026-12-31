// The hitbox of a model file: fitted once when the model is made, kept beside it.
#ifndef DAI_AGENT_MODEL_HITBOX_HPP
#define DAI_AGENT_MODEL_HITBOX_HPP

#include "daidalos.h"

#include <string>
#include <vector>

namespace daihitbox {

// Fits the model at `glb` and writes "<glb>.hit". Figures (skinned models) get
// none. False with `error` when the file cannot be read or written.
bool write_hitbox(const std::string &glb, float tolerance, std::vector<dai_compound_part> *parts, std::string *error);
void remove_hitbox(const std::string &glb);
// True when the project the file lies in asks for hitboxes (project.create does).
bool project_wants_hitboxes(const std::string &glb);
bool mark_project(const std::string &project);

}  // namespace daihitbox

#endif
