// The load of a scene as the player sees it: a loading picture that keeps moving while models,
// pictures and pipelines are made (Options::on_loading; without it nothing happens here).
#ifndef DAI_GAME_LOADING_HPP
#define DAI_GAME_LOADING_HPP

#include <chrono>
#include <cstdint>

namespace daigame {

struct Loading {
    bool active = false;                // from the new scene until its pipelines are built
    bool content = false;               // pictures were announced: they take the first part of the bar
    uint32_t pictures = 0;              // loading pictures shown
    double longest_ms = 0;              // between two of them
    std::chrono::steady_clock::time_point started, last;
};

// Shows the first loading picture and announces what the scene will draw with, so that its
// pictures are decoded side by side.
void begin_loading();
// Shows the next loading picture if one is due; true if it did. `pipelines` 0..1.
bool loading_step(float pipelines = 0.0f);
void end_loading();

}  // namespace daigame

#endif
