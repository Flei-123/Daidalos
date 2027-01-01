// Renderer setup and one frame of the game view.
#include "game_state.hpp"
#include "loading.hpp"
#include "still_picture.hpp"

#include <algorithm>
#include <chrono>

namespace daigame {
namespace {

void apply_models() {
    State &g = state();
    prewarm_part_assets();
    apply_materials(g.sync_changed);
    apply_baked_light(g.sync_changed);      // after the materials: they build the blockout meshes
    g.sync_changed = false;
}

// A hit stop has nothing between its ticks.
float shown_part(float alpha) { return state().run.frozen ? 1.0f : alpha; }

// Shake moves the picture only, never a node: the simulation does not see it.
Camera shaken(const Camera &camera, float alpha) {
    const dai_vec3 jolt = shake_offset(alpha);
    Camera out = camera;
    out.eye = dai_vec3{ camera.eye.x + jolt.x, camera.eye.y + jolt.y, camera.eye.z + jolt.z };
    out.look = dai_vec3{ camera.look.x + jolt.x, camera.look.y + jolt.y, camera.look.z + jolt.z };
    return out;
}

bool look_from(const Camera &camera) {
    dai_renderer *r = state().renderer;
    return dai_render_camera(r, camera.eye, camera.look, camera_up(camera), camera.fov, camera.near_plane,
                             camera.far_plane) == DAI_OK &&
           dai_render_lens_shift(r, 0, camera.shift) == DAI_OK;
}

// A surface or figure that did not fit is missing or white in the picture: that is said.
void report_shortage() {
    State &g = state();
    const char *why = "";
    const uint32_t refusals = dai_render_refusals(g.renderer, &why);
    if (refusals != g.refusals_seen) record_script_error("renderer", "asset", why);
    g.refusals_seen = refusals;
}

// Logged once per distinct problem, not once per frame.
void report_render_problem(bool ok) {
    State &g = state();
    const std::string problem = ok ? "" : dai_render_last_error(g.renderer);
    if (!problem.empty() && problem != g.render_problem) log("render failed: %s", problem.c_str());
    g.render_problem = problem;
}

}  // namespace

bool open_renderer(std::string *error) {
    State &g = state();
    dai_render_desc desc{};
    desc.width = g.options.width ? g.options.width : (uint32_t)g.boot.width;
    desc.height = g.options.height ? g.options.height : (uint32_t)g.boot.height;
    desc.msaa = g.boot.msaa;
    desc.fine_light = g.options.fine_light;
    char err[512] = { 0 };
    g.renderer = dai_render_create(&desc, err, sizeof(err));
    if (!g.renderer) {
        if (error) *error = std::string("renderer failed: ") + err;
        return false;
    }
    log("gpu: %s", dai_render_device_name(g.renderer));
    dai_render_loading_hook(g.renderer, [](void *) { loading_step(); }, nullptr);
    if (g.options.on_renderer) g.options.on_renderer();
    dai_doc_sync_resolver(g.sync, resolve_asset, nullptr);
    dai_render_clear_color(g.renderer, 0.05f, 0.06f, 0.08f);
    dai_render_sky(g.renderer, 1);
    g.refusals_seen = 0;
    release_ui();           // one built without a renderer has no atlas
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
    release_ui();
    if (g.renderer) dai_render_destroy(g.renderer);
    g.renderer = nullptr;
}

void dress_scene(const Camera &camera, float alpha) {
    State &g = state();
    if (!g.renderer) return;
    auto mark = std::chrono::high_resolution_clock::now();
    apply_models();
    report_shortage();
    g.times.materials += since_ms(&mark);
    loading_step();
    apply_lights(alpha, camera.eye);
    dress_screens();
    g.times.lights += since_ms(&mark);
}

void pass_over(const Camera &camera, float alpha) {
    State &g = state();
    if (!g.renderer) return;
    alpha = shown_part(alpha);
    dress_scene(camera, alpha);
    look_from(shaken(camera, alpha));
    remember_frame(things_to_draw(alpha), alpha);
    dai_render_motion_begins(g.renderer);
}

namespace {

// The first pictures of a scene upload and fill what the later ones reuse, and some take far longer
// than a tick: drawn while the loading picture is still up, none of that reaches the player.
const int SETTLE_PICTURES = 4;

// Ends the load right before the scene's first picture, so that the loading one cannot lie over it.
void settle(dai_result (*draw)(dai_renderer *, const dai_render_instance *, uint32_t), uint32_t n) {
    State &g = state();
    loading_step(1.0f);
    loading_settles();
    // Only for someone watching: an offline picture depends on how many were drawn before it.
    const int pictures = dai_render_is_realtime(g.renderer) ? SETTLE_PICTURES : 0;
    for (int i = 0; i < pictures; ++i) {
        while (dai_render_uploads_step(g.renderer)) loading_step(1.0f);
        loading_step(1.0f);
        // A growing part of the scene each time: what the card meets for the first time costs it
        // far more than any later picture, and one picture must not pay for all of it.
        draw(g.renderer, g.instances.data(), n * (uint32_t)(i + 1) / SETTLE_PICTURES);
        // Queued behind that picture: the gap on screen is then its time, not its time plus ours.
        loading_step(1.0f);
        // One at a time: the first real picture must not queue behind several of them.
        dai_render_wait(g.renderer);
    }
    dai_render_wait(g.renderer);
    end_loading();
    prepare_other_scenes();     // not sooner: it would slow down what is waited for
}

}  // namespace

bool render_frame(const Camera &camera, float alpha, bool with_hud, bool still) {
    State &g = state();
    if (!g.renderer) return false;
    if (with_hud && !still && draw_over_still(camera)) return true;
    alpha = shown_part(alpha);
    dress_scene(camera, alpha);
    auto mark = std::chrono::high_resolution_clock::now();
    loading_step();
    apply_ground();
    g.times.land += since_ms(&mark);
    loading_step();
    apply_water(alpha);
    g.times.water += since_ms(&mark);
    apply_air(alpha);
    apply_scatters();
    g.times.land += since_ms(&mark);
    const Camera from = shaken(camera, alpha);
    // Nothing is drawn: particles and screens would be laid out around the same camera.
    if (!look_from(from)) {
        report_render_problem(false);
        return false;
    }
    const uint32_t n = things_to_draw(alpha);
    apply_decals(g.lights.decals, alpha);
    apply_effects();
    show_motion(n, alpha);
    apply_postfx();
    if (g.warm_due) warm_pipelines();
    g.times.render += since_ms(&mark);
    if (!g.inspecting) apply_reflections(still);   // draws the scene as it is set up by now
    g.times.reflections += since_ms(&mark);
    refresh_screens(from, alpha, n, still);
    draw_particles(from, alpha);
    if (with_hud)
        draw_ui(lay_out_ui(DAI_INVALID_NODE, (float)dai_render_width(g.renderer), (float)dai_render_height(g.renderer)));
    dai_render_hold_light(g.renderer, g.run.paused);
    if (g.inspecting) light_for_inspection(from);      // last: it overrides what was applied
    const auto draw = still ? dai_render_still : dai_render_frame;
    g.times.render += since_ms(&mark);
    if (loading_shown()) settle(draw, n);
    const bool ok = draw(g.renderer, g.instances.data(), n) == DAI_OK;
    g.times.draw += since_ms(&mark);
    report_render_problem(ok);
    return ok;
}

}  // namespace daigame
