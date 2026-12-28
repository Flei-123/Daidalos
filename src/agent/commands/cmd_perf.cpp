// perf - what a tick and a picture cost.
#include "../perf_probe.hpp"
#include "../scene_file.hpp"
#include "../sim_input.hpp"
#include "../view_params.hpp"
#include "../platform.hpp"

#include <chrono>

namespace daiagent {
namespace {

const int MAX_PERF_TICKS = 3600;

Json phase_averages(int ticks) {
    const daigame::PhaseTimes &t = daigame::phase_times();
    Json out = Json::object();
    out.set("physics", t.physics / ticks).set("scripts", t.scripts / ticks)
       .set("sync", t.sync / ticks).set("materials", t.materials / ticks)
       .set("lights", t.lights / ticks).set("render", t.render / ticks)
       .set("ui_layout", t.ui / ticks).set("ui_paint", t.ui_paint / ticks);
    return out;
}

Result perf(const Args &args) {
    const int ticks = args.integer("ticks", 120);
    if (ticks < 1 || ticks > MAX_PERF_TICKS) return Result::fail(code::BAD_PARAM, "ticks must be 1..3600");
    Result result = ensure_session(args);
    if (!result.ok) return result;
    result = apply_effects(args);
    if (!result.ok) return result;
    InputPlan plan;
    result = plan.parse(args);
    if (!result.ok) return result;
    const bool render = args.flag("render", true) && daigame::renderer();
    if (render) {
        result = size_picture(args, (int)dai_render_width(daigame::renderer()),
                              (int)dai_render_height(daigame::renderer()));
        if (!result.ok) return result;
    }
    PerfProbe probe;
    result = probe.load_budget(session().ref);
    if (!result.ok) return result;
    daigame::phase_times() = daigame::PhaseTimes();
    double total = 0, worst = 0;
    for (int i = 0; i < ticks; ++i) {
        const auto start = std::chrono::high_resolution_clock::now();
        plan.run(i, i + 1);
        if (render) {
            daigame::Camera camera;
            result = pick_camera(args, &camera);
            if (!result.ok) return result;
            probe.frame(&camera);
        }
        const double ms = std::chrono::duration<double, std::milli>(
                              std::chrono::high_resolution_clock::now() - start).count();
        total += ms;
        if (ms > worst) worst = ms;
    }
    plan.finish();
    Json out = Json::object();
    out.set("ticks", ticks).set("frame_ms_avg", total / ticks).set("frame_ms_max", worst)
       .set("phase_ms", phase_averages(ticks)).set("memory_mb", resident_mb())
       .set("entities", dai_scene_count(daigame::scene()));
    if (render) {
        dai_renderer *r = daigame::renderer();
        probe.describe(out);
        out.set("screen_pictures", (double)daigame::phase_times().screen_pictures);
        out.set("meshes", dai_render_mesh_live(r)).set("textures", dai_render_texture_count(r))
           .set("device", dai_render_device_name(r))
           .set("width", dai_render_width(r)).set("height", dai_render_height(r));
    }
    return Result::success(out);
}

void register_perf_commands() {
    add_command({ "perf", "Steps and renders N ticks: time (GPU also per pass), draw calls, triangles, memory; judges <scene>.budget.json.",
                  join_params(join_params(join_params(session_params(), view_params()), {
                      { "ticks", INTEGER, false, "ticks to measure (default 120)" },
                      { "render", BOOLEAN, false, "also draw each tick (default true)" },
                      effects_param() }),
                      input_params()),
                  perf, true });
}

DAI_COMMAND_MODULE(register_perf_commands)

}  // namespace
}  // namespace daiagent
