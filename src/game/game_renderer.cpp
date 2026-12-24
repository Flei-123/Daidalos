// Renderer setup and one frame of the game view.
#include "game_state.hpp"

#include <algorithm>
#include <chrono>

namespace daigame {
namespace {

// The look of the world. The editor sets these from its panels; a game has
// none, so these are the engine defaults until scenes can carry them.
void set_default_look(dai_renderer *r) {
    dai_render_sun(r, dai_vec3{ 0.42f, 0.80f, 0.42f }, dai_vec3{ 1.0f, 0.95f, 0.86f }, 1.3f);
    dai_render_ambient(r, dai_vec3{ 0.24f, 0.40f, 0.72f }, dai_vec3{ 0.26f, 0.24f, 0.20f }, 0.38f);
    dai_render_exposure(r, 0.45f);
    dai_render_clear_color(r, 0.05f, 0.06f, 0.08f);
    dai_render_shadow_extent(r, 24.0f);
    dai_render_sky(r, 1);
}

// A system font; one that fails to load costs the labels, not the game.
void load_font(dai_renderer *r) {
    State &g = state();
    char err[256] = { 0 };
    g.font = dai_font_load_ui(16.0f, err, sizeof(err));
    if (!g.font) {
        log("no UI font (%s) - text components will not draw", err);
        return;
    }
    uint32_t w = 0, h = 0;
    const uint8_t *atlas = dai_font_atlas(g.font, &w, &h);
    std::vector<uint8_t> rgba((size_t)w * h * 4, 255);
    for (size_t i = 0; i < (size_t)w * h; ++i) rgba[i * 4 + 3] = atlas[i];
    g.ui = dai_ui_create(g.font, dai_render_texture_create(r, rgba.data(), w, h, 0));
}

double since_ms(std::chrono::high_resolution_clock::time_point *mark) {
    const auto now = std::chrono::high_resolution_clock::now();
    const double ms = std::chrono::duration<double, std::milli>(now - *mark).count();
    *mark = now;
    return ms;
}

}  // namespace

bool open_renderer(std::string *error) {
    State &g = state();
    dai_render_desc desc{};
    desc.width = g.options.width ? g.options.width : (uint32_t)g.boot.width;
    desc.height = g.options.height ? g.options.height : (uint32_t)g.boot.height;
    desc.msaa = g.boot.msaa;
    char err[512] = { 0 };
    g.renderer = dai_render_create(&desc, err, sizeof(err));
    if (!g.renderer) {
        if (error) *error = std::string("renderer failed: ") + err;
        return false;
    }
    log("gpu: %s", dai_render_device_name(g.renderer));
    dai_doc_sync_resolver(g.sync, resolve_asset, nullptr);
    set_default_look(g.renderer);
    load_font(g.renderer);
    load_strings(g.boot.language);
    return true;
}

void close_renderer() {
    State &g = state();
    release_assets();
    if (g.ui) dai_ui_destroy(g.ui);
    if (g.font) dai_font_free(g.font);
    if (g.strings) dai_strings_destroy(g.strings);
    if (g.renderer) dai_render_destroy(g.renderer);
    g.ui = nullptr;
    g.font = nullptr;
    g.strings = nullptr;
    g.renderer = nullptr;
}

bool render_frame(const Camera &camera, float alpha, bool with_hud) {
    State &g = state();
    if (!g.renderer) return false;
    auto mark = std::chrono::high_resolution_clock::now();
    apply_materials(g.sync_changed);
    g.sync_changed = false;
    g.times.materials += since_ms(&mark);
    apply_lights();
    g.times.lights += since_ms(&mark);
    // Shake moves the picture only, never a node: the simulation does not see it.
    const dai_vec3 jolt = shake_offset();
    const Camera shaken{ { camera.eye.x + jolt.x, camera.eye.y + jolt.y, camera.eye.z + jolt.z },
                         { camera.look.x + jolt.x, camera.look.y + jolt.y, camera.look.z + jolt.z },
                         camera.fov };
    dai_render_camera(g.renderer, shaken.eye, shaken.look, dai_vec3{ 0, 1, 0 },
                      shaken.fov, 0.1f, 500.0f);
    // A model asset draws several parts per entity.
    g.instances.resize(std::max<size_t>(4096, dai_scene_count(g.scene) * 4));
    const uint32_t n = dai_scene_instances(g.scene, g.instances.data(),
                                           (uint32_t)g.instances.size(), alpha);
    if (with_hud)
        draw_hud((float)dai_render_width(g.renderer), (float)dai_render_height(g.renderer));
    apply_effects();
    if (g.fx_on) dai_render_postfx(g.renderer, &g.fx);
    draw_particles(shaken);
    const bool ok = dai_render_frame(g.renderer, g.instances.data(), n) == DAI_OK;
    g.times.render += since_ms(&mark);
    if (!ok) log("render failed: %s", dai_render_last_error(g.renderer));
    return ok;
}

}  // namespace daigame
