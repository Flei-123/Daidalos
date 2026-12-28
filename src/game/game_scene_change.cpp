// Leaving one scene for another inside a run: game.changeScene. A scene always
// gets a fresh world, so nothing of the old one can linger; the run goes on.
#include "game_state.hpp"

#include <utility>

namespace daigame {
namespace {

const char SCENE_KEY[] = "run-scene";      // game.scene()

// What is per scene in the renderer and not rebuilt from the new document.
void release_scene_pictures() {
    release_land();
    release_reflections();
    release_baked_light();
}

}  // namespace

uint64_t run_tick() {
    const State &g = state();
    return g.tick_base + dai_current_tick(g.world);
}

uint64_t scene_began() { return state().tick_base; }

void enter_scene(const std::string &scene) {
    State &g = state();
    g.scene_path = scene;
    g.run.memory[SCENE_KEY] = scene;
}

bool has_scene_of(const std::map<std::string, std::string> &memory) {
    const auto scene = memory.find(SCENE_KEY);
    return scene != memory.end() && dai_vfs_exists(scene->second.c_str());
}

void change_scene(const std::string &scene) {
    State &g = state();
    if (!dai_vfs_exists(scene.c_str())) {
        record_script_error("game.changeScene", "frame", "no scene '" + scene + "'");
        return;
    }
    const std::string left = g.scene_path;
    const std::map<std::string, std::string> memory = memory_across_scenes(g.run.memory);
    const bool replaying = g.run.replaying;
    const double accumulator = g.run.accumulator, progress = g.run.goal.progress;
    const Input input = g.input;                // a key held through the door stays held
    std::vector<ScriptError> errors = std::move(g.errors);
    std::vector<Event> events = std::move(g.events);

    g.tick_base = run_tick();
    release_scene_pictures();
    unload_run();

    g.errors = std::move(errors);
    g.events = std::move(events);
    g.input = input;
    g.run.memory = memory;
    g.run.replaying = replaying;
    g.run.accumulator = accumulator;
    g.run.goal.progress = progress;

    std::string error;
    if (!load_run(scene, &error)) {
        // The file is there but broken: stay playable rather than in no world.
        record_script_error("game.changeScene", "frame", error);
        unload_run();
        g.run.memory = memory;
        if (!load_run(left, &error)) log("changeScene: cannot return to %s: %s", left.c_str(), error.c_str());
    }
    finish_load();
    begin_play();
}

}  // namespace daigame
