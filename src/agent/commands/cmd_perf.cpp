// perf - what a tick and a picture cost.
#include "../scene_file.hpp"
#include "../sim_input.hpp"

#include <chrono>
#include <cstdio>
#include <unistd.h>

namespace daiagent {
namespace {

const int MAX_PERF_TICKS = 3600;

double resident_mb() {
    FILE *f = std::fopen("/proc/self/statm", "r");
    if (!f) return 0;
    long total = 0, resident = 0;
    const int read = std::fscanf(f, "%ld %ld", &total, &resident);
    std::fclose(f);
    return read == 2 ? (double)resident * (double)sysconf(_SC_PAGESIZE) / (1024.0 * 1024.0) : 0;
}

// Upper bound: every instance handed to the renderer, before culling.
unsigned long long triangles() {
    dai_renderer *r = daigame::renderer();
    std::vector<dai_render_instance> inst(4096);
    const uint32_t n = dai_scene_instances(daigame::scene(), inst.data(), (uint32_t)inst.size(), 1.0f);
    unsigned long long sum = 0;
    for (uint32_t i = 0; i < n; ++i) sum += dai_render_mesh_tris(r, inst[i].mesh);
    return sum;
}

Json phase_averages(int ticks) {
    const daigame::PhaseTimes &t = daigame::phase_times();
    Json out = Json::object();
    out.set("physics", t.physics / ticks).set("scripts", t.scripts / ticks)
       .set("sync", t.sync / ticks).set("materials", t.materials / ticks)
       .set("lights", t.lights / ticks).set("render", t.render / ticks);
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
    daigame::phase_times() = daigame::PhaseTimes();
    double total = 0, worst = 0, gpu = 0;
    for (int i = 0; i < ticks; ++i) {
        const auto start = std::chrono::high_resolution_clock::now();
        plan.run(i, i + 1);
        if (render) {
            daigame::render_frame(daigame::game_camera(), 1.0f, true);
            gpu += dai_render_last_gpu_ms(daigame::renderer());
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
        out.set("draw_calls", dai_render_last_draws(r)).set("triangles", triangles())
           .set("meshes", dai_render_mesh_live(r)).set("textures", dai_render_texture_count(r))
           .set("texture_mb", (double)dai_render_texture_bytes(r) / (1024.0 * 1024.0))
           .set("gpu_ms_avg", gpu / ticks)
           .set("device", dai_render_device_name(r))
           .set("width", dai_render_width(r)).set("height", dai_render_height(r));
    }
    return Result::success(out);
}

void register_perf_commands() {
    add_command({ "perf", "Steps and renders N ticks and reports time, draw calls, triangles, memory.",
                  join_params(join_params(session_params(), {
                      { "ticks", INTEGER, false, "ticks to measure (default 120)" },
                      { "render", BOOLEAN, false, "also draw each tick (default true)" },
                      effects_param() }),
                      input_params()),
                  perf, true });
}

DAI_COMMAND_MODULE(register_perf_commands)

}  // namespace
}  // namespace daiagent
