// Renderer setup and one frame of the game view.
#include "game_state.hpp"

#include <algorithm>
#include <chrono>

namespace daigame {
namespace {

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
    dai_render_clear_color(g.renderer, 0.05f, 0.06f, 0.08f);
    dai_render_sky(g.renderer, 1);
    load_font(g.renderer);
    load_strings(g.boot.language);
    return true;
}

void close_renderer() {
    State &g = state();
    release_baked_light();
    release_reflections();
    release_sky();
    release_land();
    release_glows();
    release_made_shapes();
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

bool render_frame(const Camera &camera, float alpha, bool with_hud, bool still) {
    State &g = state();
    if (!g.renderer) return false;
    auto mark = std::chrono::high_resolution_clock::now();
    apply_materials(g.sync_changed);
    apply_baked_light(g.sync_changed);      // after the materials: they build the blockout meshes
    g.sync_changed = false;
    g.times.materials += since_ms(&mark);
    apply_lights(alpha);
    dress_screens();
    apply_ground();
    apply_water(alpha);
    apply_air(alpha);
    apply_scatters();
    g.times.lights += since_ms(&mark);
    // Shake moves the picture only, never a node: the simulation does not see it.
    const dai_vec3 jolt = shake_offset();
    Camera shaken = camera;
    shaken.eye = dai_vec3{ camera.eye.x + jolt.x, camera.eye.y + jolt.y, camera.eye.z + jolt.z };
    shaken.look = dai_vec3{ camera.look.x + jolt.x, camera.look.y + jolt.y, camera.look.z + jolt.z };
    dai_render_camera(g.renderer, shaken.eye, shaken.look, camera_up(shaken),
                      shaken.fov, shaken.near_plane, shaken.far_plane);
    dai_render_lens_shift(g.renderer, 0, shaken.shift);
    // A model asset draws several parts per entity.
    g.instances.resize(std::max<size_t>(8192, dai_scene_count(g.scene) * 4));
    hide_posed_nodes();
    const uint32_t n = add_made_shapes(add_posed_models(dai_scene_instances(g.scene, g.instances.data(),
                                                            (uint32_t)g.instances.size(), alpha)));
    apply_effects();
    apply_postfx();
    apply_reflections();        // draws the scene as it is set up by now
    refresh_screens(shaken, alpha, n, still);
    draw_particles(shaken, alpha);
    if (with_hud)
        draw_ui(lay_out_ui(DAI_INVALID_NODE, (float)dai_render_width(g.renderer), (float)dai_render_height(g.renderer)));
    const auto draw = still ? dai_render_still : dai_render_frame;
    const bool ok = draw(g.renderer, g.instances.data(), n) == DAI_OK;
    g.times.render += since_ms(&mark);
    const std::string problem = ok ? "" : dai_render_last_error(g.renderer);
    if (!problem.empty() && problem != g.render_problem) log("render failed: %s", problem.c_str());
    g.render_problem = problem;
    return ok;
}

}  // namespace daigame
