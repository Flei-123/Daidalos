// Everything a scene and its parts can draw with is built before its first picture, so that
// nothing that comes on later (steam, rain, a decal, a floor) stops the game to compile.
#include "game_state.hpp"
#include "parts/parts.hpp"

#include <chrono>
#include <thread>

namespace daigame {
namespace {

const auto WAIT_WITHOUT_PICTURE = std::chrono::milliseconds(2);

}  // namespace

void warm_pipelines() {
    State &g = state();
    g.warm_due = false;
    const auto start = std::chrono::steady_clock::now();
    preload_part_looks();
    apply_materials(true);      // nodes keep the materials they had
    dai_render_warm_begin(g.renderer);
    uint32_t done = 0, total = 0;
    float seconds = 0.0f;
    while (!dai_render_warm_poll(g.renderer, &done, &total)) {
        seconds = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
        if (g.options.on_loading) g.options.on_loading(total ? (float)done / (float)total : 0.0f, seconds);
        else std::this_thread::sleep_for(WAIT_WITHOUT_PICTURE);
    }
    log("pipelines: %u built ahead in %.0f ms", total,
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}

}  // namespace daigame
