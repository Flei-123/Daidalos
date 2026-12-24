// The door to the Aulos studio (music.*, sound.*): project relative paths in,
// the studio's JSON reply out. Formats: docs/SOUND.md.
#ifndef DAI_AGENT_STUDIO_BRIDGE_HPP
#define DAI_AGENT_STUDIO_BRIDGE_HPP

#include "registry.hpp"

#include <string>

namespace daiagent {

// Where the sound bank of a project lives (the game loads it from there).
constexpr const char *PROJECT_BANK = "assets/audio/bank.json";

// project=, else DAI_PROJECT, else "".
std::string audio_project(const Args &args);
// `path` inside the project; absolute paths and runs without a project keep it.
std::string audio_path(const Args &args, const std::string &path);

// The call's parameters as the studio gets them: everything passed on, the
// named path parameters resolved against the project.
Json studio_params(const Args &args, const std::vector<const char *> &paths);

Result run_studio(const std::string &command, const Json &params);

}  // namespace daiagent

#endif
