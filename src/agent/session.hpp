// What survives between two commands of one `dai serve` process: the running
// game and the recording of everything that was fed into it.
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

// One thing done to the running game, at the tick it happened.
struct Recorded {
    enum Kind { KEY, MOUSE, EVAL };
    uint64_t tick;
    Kind kind;
    std::string text;       // key name or code
    bool down = false;
    double dx = 0, dy = 0;
    int buttons = 0;
};

struct Session {
    bool running = false;
    SceneRef ref;
    uint32_t seed = 1;
    std::string save_dir;               // temporary, removed with the session
    std::string render_error;           // why there is no renderer
    std::vector<Recorded> recording;
    size_t errors_reported = 0;         // script errors already sent
};

Session &session();

// project/scene from the arguments, the running session or DAI_PROJECT.
Result resolve_scene(const Args &args, SceneRef *out);
Result start_session(const SceneRef &ref, uint32_t seed, uint32_t width, uint32_t height);
void stop_session();
// Starts a session unless one for the named scene is already running.
Result ensure_session(const Args &args);

// The `effects` argument of everything that draws, on top of what the scene and
// its scripts ask for. Without the argument an earlier one is taken back.
Param effects_param();
Result apply_effects(const Args &args);

void apply(const Recorded &input);      // performs and records it
uint64_t current_tick();
// Physics checksum mixed with every node's transform: scripts move nodes that
// have no body, and those count too.
std::string state_checksum();
// Script errors that appeared since the last call, as JSON.
Json new_errors();

}  // namespace daiagent

#endif
