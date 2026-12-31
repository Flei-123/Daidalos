#include "loading.hpp"

#include "game_state.hpp"
#include "scene_names.hpp"

#include <algorithm>

namespace daigame {
namespace {

using Clock = std::chrono::steady_clock;

const double PICTURE_EVERY_MS = 16.0;
const float CONTENT_SHARE = 0.8f;       // of the bar, when pictures have to be made

double ms_between(Clock::time_point from, Clock::time_point to) {
    return std::chrono::duration<double, std::milli>(to - from).count();
}

float bar(const State &g, float pipelines) {
    if (!g.loading.content) return pipelines;
    uint32_t loaded = 0, announced = 0;
    dai_render_texture_announced(g.renderer, &loaded, &announced);
    const float content = announced ? (float)loaded / (float)announced : 1.0f;
    return CONTENT_SHARE * content + (1.0f - CONTENT_SHARE) * pipelines;
}

void show(float pipelines) {
    State &g = state();
    const Clock::time_point now = Clock::now();
    if (g.loading.pictures) g.loading.longest_ms = std::max(g.loading.longest_ms, ms_between(g.loading.last, now));
    g.loading.last = now;
    ++g.loading.pictures;
    g.options.on_loading(bar(g, pipelines), (float)(ms_between(g.loading.started, now) / 1000.0));
}

void announce_scene() {
    State &g = state();
    const Named named = named_by(g.doc);
    for (const std::string &model : named.models) {
        announce_asset(model);
        loading_step();
    }
    for (const std::string &material : named.materials) {
        announce_material(material);
        loading_step();
    }
    uint32_t loaded = 0, announced = 0;
    dai_render_texture_announced(g.renderer, &loaded, &announced);
    g.loading.content = announced > 0;
}

}  // namespace

bool loading_step(float pipelines) {
    const State &g = state();
    if (!g.loading.active || ms_between(g.loading.last, Clock::now()) < PICTURE_EVERY_MS) return false;
    show(pipelines);
    return true;
}

void begin_loading() {
    State &g = state();
    if (!g.renderer) return;
    if (g.options.on_loading) {
        g.loading = Loading();
        g.loading.active = true;
        g.loading.started = Clock::now();
        show(0.0f);
    }
    // Announced with or without a picture: side by side is faster either way.
    announce_scene();
}

void end_loading() {
    State &g = state();
    if (!g.renderer) return;
    uint32_t made_beside = 0, announced = 0;
    dai_render_texture_announced(g.renderer, &made_beside, &announced);
    dai_render_texture_announce_end(g.renderer);
    if (!g.loading.active) return;
    show(1.0f);
    log("loading: %u pictures in %.1f s, longest gap %.0f ms, %u textures made beside", g.loading.pictures,
        ms_between(g.loading.started, Clock::now()) / 1000.0, g.loading.longest_ms, made_beside);
    g.loading.active = false;
}

}  // namespace daigame
