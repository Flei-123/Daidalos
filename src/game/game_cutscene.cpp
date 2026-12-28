// The hooks of a playing sequence into the tick, the camera and the input. The
// sequence itself is src/film/live/.
#include "game_state.hpp"
#include "staging.hpp"

#include "../film/live/playback.hpp"

#include <cmath>

namespace daigame {
namespace {

CutsceneRun &cut() { return state().run.cutscene; }

long ticks_of(double seconds) { return std::lround(seconds / tick_seconds()); }

bool skip_down() { return script_key_down(cut().skip_key.c_str()); }

// The camera, grade and eyelids of where the sequence stands now.
void show(double time) {
    CutsceneRun &run = cut();
    run.view = run.playback->view(time, node_camera());
    std::string effects = run.playback->effects(time);
    // nobody watches what is skipped: the eyes are shut until it is over
    if (cutscene_hurry()) effects += " lids=1";
    state().effects.sequence = effects;
}

void finish() {
    CutsceneRun &run = cut();
    state().effects.sequence.clear();
    run.playback.reset();
    run.done = true;
    run.release = skip_down();
}

}  // namespace

bool play_cutscene(const std::string &path, std::string *error) {
    // the film renderer directs the scene itself; the game's own sequence stays out of it
    if (state().filming) return true;
    auto playback = std::make_shared<daifilm::Playback>();
    if (!playback->open(path, error)) return false;
    CutsceneRun &run = cut();
    run.playback = playback;
    run.ticks = run.held = 0;
    run.done = run.release = false;
    run.fresh = true;
    run.playback->write(0);
    show(0);
    return true;
}

void stop_cutscene() {
    if (cut().playback) finish();
}

double cutscene_time() { return cut().ticks * tick_seconds(); }

void cutscene_before_tick() {
    if (cut().playback) cut().playback->write(cutscene_time());
}

void cutscene_after_tick() {
    CutsceneRun &run = cut();
    if (run.release) run.release = skip_down();
    if (!run.playback) return;
    run.held = skip_down() ? run.held + 1 : 0;
    if (run.fresh) {
        run.fresh = false;          // play() has shown its first moment already
        return;
    }
    // the picture of the moment that was just simulated, not of the next one
    double time = cutscene_time();
    const bool over = ++run.ticks >= ticks_of(run.playback->duration());
    // the last moment is written too: the scene ends where the file says
    if (over) run.playback->write(time = run.playback->duration());
    show(time);
    if (over) finish();
}

bool cutscene_view(Camera *out) {
    if (!cut().playback) return false;
    *out = cut().view;
    return true;
}

bool cutscene_holds_input() { return cut().playback || cut().release; }

bool cutscene_hurry() {
    const CutsceneRun &run = cut();
    return run.playback && !run.skip_key.empty() && run.held >= ticks_of(run.skip_hold);
}

}  // namespace daigame
