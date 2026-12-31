// The load of a scene as the player sees it: a loading picture that keeps moving while models,
// pictures and pipelines are made (Options::on_loading; without it nothing happens here).
#ifndef DAI_GAME_LOADING_HPP
#define DAI_GAME_LOADING_HPP

#include <chrono>
#include <cstdint>
#include <functional>

namespace daigame {

struct Loading {
    bool active = false;                // from the new scene until its pipelines are built
    bool content = false;               // pictures were announced: they take the first part of the bar
    uint32_t pictures = 0;              // loading pictures shown
    double longest_ms = 0;              // between two of them
    double made_ms = -1;                // the same up to the first game picture, -1 before that
    std::chrono::steady_clock::time_point started, last;
};

// Shows the first loading picture and announces what the scene will draw with, so that its
// pictures are decoded side by side.
void begin_loading();
/* The first loading picture, for what comes before the scene is there to be announced. */
void open_loading();
// Shows the next loading picture if one is due; true if it did. `pipelines` 0..1.
bool loading_step(float pipelines = 0.0f);
void end_loading();
bool loading_shown();       // between open_loading and end_loading
/* Everything is made, what follows are the first game pictures: the log names their gaps apart. */
void loading_settles();
/* Runs `work` on a thread of its own and keeps the loading picture moving until it is done; without
 * a loading picture it just runs it. `work` must not touch the renderer, which draws meanwhile. */
void load_beside(const std::function<void()> &work);

}  // namespace daigame

#endif
