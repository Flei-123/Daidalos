// A sequence in the running game (docs/FILM.md "In the game"): counted in ticks,
// so a rewind, a replay and a skip arrive at the same state.
#ifndef DAI_GAME_CUTSCENE_HPP
#define DAI_GAME_CUTSCENE_HPP

#include "game.hpp"

#include <memory>
#include <string>

namespace daifilm { class Playback; }

namespace daigame {

struct CutsceneRun {
    std::shared_ptr<daifilm::Playback> playback;    // set while one plays
    long ticks = 0;                 // of it that have passed
    bool fresh = false;             // started inside this tick
    bool done = false;              // one has played to its end
    std::string skip_key = "space";
    double skip_hold = 1.0;         // seconds
    long held = 0;                  // ticks the skip key has been down
    bool release = false;           // over, but the skip key is still down
    Camera view;
};

bool play_cutscene(const std::string &path, std::string *error);
void stop_cutscene();
double cutscene_time();             // seconds

void cutscene_before_tick();
void cutscene_after_tick();
bool cutscene_view(Camera *out);    // false: the game's own camera is on
bool cutscene_holds_input();        // behaviours see no key and no mouse
bool cutscene_hurry();              // skipping: ticks run as fast as they can

}  // namespace daigame

#endif
