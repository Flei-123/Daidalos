// The eye under water dulls what is heard: the mix state "underwater" of the
// project's bank (docs/SOUND.md), and its events "dive_in" and "dive_out".
#include "dive_sound.hpp"

#include "game_flood.hpp"
#include "../game_state.hpp"

#include "dai_audio_control.h"

namespace daigame {
namespace {

const float FADE_SECONDS = 0.15f;       // ears fill at once, a slower fade sounds like a slider

void tell_mixer(bool under) {
    if (state().audio) dai_audio_state(state().audio, "underwater", under, FADE_SECONDS);
}

}  // namespace

void update_dive_sound() {
    FloodRun &run = state().run.flood;
    float depth = 0;
    const bool under = water_depth_at(game_camera().eye, &depth) && depth > 0;
    if (under == run.under) return;
    run.under = under;
    tell_mixer(under);
    record_sound_event("state", "underwater", under ? "on" : "off", 0);
}

void release_dive_sound() {
    if (state().run.flood.under) tell_mixer(false);
}

}  // namespace daigame
