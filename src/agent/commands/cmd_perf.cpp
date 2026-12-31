// perf - what a tick and a picture cost.
#include "../perf_probe.hpp"
#include "../scene_file.hpp"
#include "../sim_input.hpp"
#include "../view_params.hpp"
#include "../platform.hpp"

#include <algorithm>
#include <chrono>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace daiagent {
namespace {

const int MAX_PERF_TICKS = 36000;
const double SLOW_FRAME_MS = 33.4;      // two refreshes at 60 Hz: seen as a hitch

// The spread of the frame times: an average hides the one hitch.
void describe_spread(std::vector<double> ms, Json *out) {
    std::sort(ms.begin(), ms.end());
    const auto at = [&](double share) { return ms[(size_t)(share * (double)(ms.size() - 1) + 0.5)]; };
    const auto slow = ms.end() - std::upper_bound(ms.begin(), ms.end(), SLOW_FRAME_MS);
    out->set("frame_ms_p50", at(0.5)).set("frame_ms_p95", at(0.95)).set("frame_ms_p99", at(0.99))
        .set("frames_over_33ms", (double)slow);
}

struct Phase {
    const char *name;
    double daigame::PhaseTimes::*spent;
};

const Phase PHASES[] = {
    { "physics", &daigame::PhaseTimes::physics },     { "scripts", &daigame::PhaseTimes::scripts },
    { "surroundings", &daigame::PhaseTimes::surroundings }, { "motion", &daigame::PhaseTimes::motion },
    { "emitters", &daigame::PhaseTimes::emitters },
    { "sync", &daigame::PhaseTimes::sync },           { "materials", &daigame::PhaseTimes::materials },
    { "lights", &daigame::PhaseTimes::lights },       { "water", &daigame::PhaseTimes::water },
    { "land", &daigame::PhaseTimes::land },           { "render", &daigame::PhaseTimes::render },
    { "reflections", &daigame::PhaseTimes::reflections }, { "draw", &daigame::PhaseTimes::draw },
    { "ui_layout", &daigame::PhaseTimes::ui },        { "ui_paint", &daigame::PhaseTimes::ui_paint },
};

double median(std::vector<double> values) {
    std::nth_element(values.begin(), values.begin() + (long)(values.size() / 2), values.end());
    return values[values.size() / 2];
}

// readings: the running totals before the first tick and after each one. The first picture loads
// for seconds, which an average spreads over every tick; the median is what a running game pays.
void describe_phases(const std::vector<daigame::PhaseTimes> &readings, Json *out) {
    const size_t ticks = readings.size() - 1;
    Json average = Json::object(), typical = Json::object();
    for (const Phase &phase : PHASES) {
        std::vector<double> spent;
        for (size_t i = 0; i < ticks; ++i)
            spent.push_back(readings[i + 1].*phase.spent - readings[i].*phase.spent);
        average.set(phase.name, readings.back().*phase.spent / (double)ticks);
        typical.set(phase.name, median(spent));
    }
    out->set("phase_ms", average).set("phase_ms_p50", typical);
}

// Which tick was late and what it spent its time on: an average hides a single hitch.
Json describe_slow(const std::vector<double> &ms, const std::vector<daigame::PhaseTimes> &readings) {
    const size_t SHOWN = 20;
    Json out = Json::array();
    for (size_t i = 0; i < ms.size() && out.size() < SHOWN; ++i) {
        if (ms[i] <= SLOW_FRAME_MS) continue;
        Json spent = Json::object();
        for (const Phase &phase : PHASES) {
            const double part = readings[i + 1].*phase.spent - readings[i].*phase.spent;
            if (part >= 1.0) spent.set(phase.name, part);
        }
        out.push(Json::object().set("tick", (double)i).set("ms", ms[i]).set("phase_ms", spent));
    }
    return out;
}

// The scripts that cost most, ms per tick. `before`: what they had cost when measuring began.
Json describe_scripts(const std::map<std::string, double> &before, int ticks) {
    const size_t SHOWN = 8;
    std::vector<std::pair<double, std::string>> costs;
    for (const auto &now : daigame::script_costs()) {
        const auto had = before.find(now.first);
        costs.push_back({ (now.second - (had == before.end() ? 0 : had->second)) / ticks, now.first });
    }
    std::sort(costs.rbegin(), costs.rend());
    if (costs.size() > SHOWN) costs.resize(SHOWN);
    Json out = Json::object();
    for (const auto &cost : costs) out.set(cost.second, cost.first);
    return out;
}

Result perf(const Args &args) {
    const int ticks = args.integer("ticks", 120);
    if (ticks < 1 || ticks > MAX_PERF_TICKS) return Result::fail(code::BAD_PARAM, "ticks must be 1..36000");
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
    if (render) dai_render_realtime(daigame::renderer(), args.flag("realtime", false));
    PerfProbe probe;
    result = probe.load_budget(session().ref);
    if (!result.ok) return result;
    daigame::phase_times() = daigame::PhaseTimes();
    const double built_before = render ? dai_render_pipeline_ms(daigame::renderer()) : 0;
    const std::map<std::string, double> scripts_before = daigame::script_costs();
    double total = 0, worst = 0;
    std::vector<double> times;
    Json loads = Json::array();
    std::vector<daigame::PhaseTimes> readings(1);
    for (int i = 0; i < ticks; ++i) {
        const auto start = std::chrono::steady_clock::now();
        plan.run(i, i + 1);
        if (render) {
            daigame::Camera camera;
            result = pick_camera(args, &camera);
            if (!result.ok) return result;
            probe.frame(&camera);
        }
        const double ms = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - start).count();
        double gap = 0;
        if (daigame::load_since(start, &gap))
            loads.push(Json::object().set("tick", (double)i).set("total_ms", ms).set("longest_gap_ms", gap));
        total += ms;
        times.push_back(ms);
        readings.push_back(daigame::phase_times());
        if (ms > worst) worst = ms;
    }
    plan.finish();
    Json out = Json::object();
    out.set("ticks", ticks).set("frame_ms_avg", total / ticks).set("frame_ms_max", worst)
       .set("memory_mb", resident_mb())
       .set("entities", dai_scene_count(daigame::scene()));
    describe_phases(readings, &out);
    out.set("slow_frames", describe_slow(times, readings));
    out.set("loads", loads);
    describe_spread(times, &out);
    out.set("script_ms", describe_scripts(scripts_before, ticks));
    if (render) {
        dai_renderer *r = daigame::renderer();
        probe.describe(out);
        out.set("pipeline_build_ms", dai_render_pipeline_ms(r) - built_before);
        out.set("screen_pictures", (double)daigame::phase_times().screen_pictures);
        out.set("meshes", dai_render_mesh_live(r)).set("textures", dai_render_texture_live(r))
           .set("materials", dai_render_material_live(r))
           .set("device", dai_render_device_name(r))
           .set("width", dai_render_width(r)).set("height", dai_render_height(r))
           .set("scene_height", dai_render_scene_height(r));
        dai_render_realtime(r, 0);
    }
    return Result::success(out);
}

void register_perf_commands() {
    add_command({ "perf", "Steps and renders N ticks: time (GPU also per pass), draw calls, triangles, memory; judges <scene>.budget.json.",
                  join_params(join_params(join_params(session_params(), view_params()), {
                      { "ticks", INTEGER, false, "ticks to measure (default 120)" },
                      { "render", BOOLEAN, false, "also draw each tick (default true)" },
                      { "realtime", BOOLEAN, false, "let a slow GPU draw fewer lines, as for a player (default false)" },
                      effects_param() }),
                      input_params()),
                  perf, true });
}

DAI_COMMAND_MODULE(register_perf_commands)

}  // namespace
}  // namespace daiagent
