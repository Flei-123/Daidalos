// Everything a scene and its parts can draw with is built before its first picture, so that
// nothing that comes on later (steam, rain, a decal, a floor) stops the game to compile.
#include "game_state.hpp"
#include "parts/parts.hpp"

#include <chrono>
#include <thread>

namespace daigame {
namespace {

const auto WARM_POLL = std::chrono::milliseconds(2);

}  // namespace

void warm_pipelines() {
    State &g = state();
    g.warm_due = false;
    const auto start = std::chrono::steady_clock::now();
    preload_part_looks();
    apply_materials(true);      // nodes keep the materials they had
    dai_render_warm_begin(g.renderer);
    uint32_t done = 0, total = 0;
    while (!dai_render_warm_poll(g.renderer, &done, &total)) {
        if (!loading_step(total ? (float)done / (float)total : 0.0f)) std::this_thread::sleep_for(WARM_POLL);
    }
    // Before the first frame of the scene, whatever draws it: it would take all of them at once.
    while (dai_render_uploads_step(g.renderer)) loading_step(1.0f);
    log("pipelines: %u built ahead in %.0f ms", total,
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}

}  // namespace daigame
