// What survives between two commands of one `dai serve` process: the running
// game. Its recording lives in the game itself (src/game/timeline.hpp).
#ifndef DAI_AGENT_SESSION_HPP
#define DAI_AGENT_SESSION_HPP

#include "registry.hpp"
#include "game.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace daiagent {

struct SceneRef {
    std::string project;    // directory
    std::string scene;      // relative to it, forward slashes
    std::string path() const { return project + "/" + scene; }
};

struct Session {
    bool running = false;
    SceneRef ref;
    uint32_t seed = 1;
    std::string save_dir;               // temporary, removed with the session
    std::string render_error;           // why there is no renderer
    size_t errors_reported = 0;         // script errors already sent
};

Session &session();

// project/scene from the arguments, the running session or DAI_PROJECT.
Result resolve_scene(const Args &args, SceneRef *out);
Result start_session(const SceneRef &ref, uint32_t seed, uint32_t width, uint32_t height,
                     const std::string &feel = std::string(), bool pausable = false, bool fine_light = false);
void stop_session();
// Starts a session unless one for the named scene is already running.
Result ensure_session(const Args &args);

// The `effects` argument of everything that draws, on top of what the scene and
// its scripts ask for. Without the argument an earlier one is taken back.
Param effects_param();
Result apply_effects(const Args &args);

uint64_t current_tick();
// "running", "won" or "lost" with reason and progress, as the game reports it.
Json goal_json();
// Script errors that appeared since the last call, as JSON.
Json new_errors();

}  // namespace daiagent

#endif
