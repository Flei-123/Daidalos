#include "perf_probe.hpp"

#include "text_file.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace daiagent {
namespace {

// Upper bound: every instance handed to the renderer, before culling.
double scene_triangles(dai_renderer *r) {
    std::vector<dai_render_instance> instances(std::max<size_t>(4096, dai_scene_count(daigame::scene()) * 4));
    const uint32_t n = dai_scene_instances(daigame::scene(), instances.data(), (uint32_t)instances.size(), 1.0f);
    double sum = 0;
    for (uint32_t i = 0; i < n; ++i) sum += dai_render_mesh_tris(r, instances[i].mesh);
    return sum;
}

// A CPU rasterizer's "GPU time" follows the load of the machine, not the scene.
bool software_renderer(dai_renderer *r) {
    const char *name = dai_render_device_name(r);
    return std::strstr(name, "llvmpipe") || std::strstr(name, "SwiftShader");
}

std::string over_text(const char *what, double value, double limit, uint64_t tick) {
    char text[128];
    std::snprintf(text, sizeof(text), "%s %.6g > %.6g (tick %llu)", what, value, limit,
                  (unsigned long long)tick);
    return text;
}

}  // namespace

bool PerfProbe::frame() {
    dai_renderer *r = daigame::renderer();
    if (!r || !daigame::render_frame(daigame::game_camera(), 1.0f, true)) return false;
    const uint64_t tick = current_tick();
    triangles_.take(scene_triangles(r), tick);
    draw_calls_.take(dai_render_last_draws(r), tick);
    texture_mb_.take((double)dai_render_texture_bytes(r) / (1024.0 * 1024.0), tick);
    gpu_ms_.push_back(dai_render_last_gpu_ms(r));
    return true;
}

Result PerfProbe::load_budget(const SceneRef &ref) {
    std::string path = ref.path(), text, error;
    const size_t dot = path.find_last_of('.');
    if (dot != std::string::npos && dot > path.find_last_of('/')) path.resize(dot);
    path += ".budget.json";
    if (!read_text(path, &text)) return Result();
    daijson::Document doc;
    if (!doc.parse(text.data(), text.size(), &error))
        return Result::fail(code::BAD_PARAM, path + ": " + error);
    struct Limit { const char *name; double *value; };
    const Limit limits[] = { { "triangles", &max_triangles_ }, { "draw_calls", &max_draw_calls_ },
                             { "texture_mb", &max_texture_mb_ }, { "gpu_ms", &max_gpu_ms_ } };
    for (const daijson::Member &m : doc.root()->members) {
        const Limit *limit = std::find_if(std::begin(limits), std::end(limits),
                                          [&](const Limit &l) { return m.key == l.name; });
        if (limit == std::end(limits) || m.value->type != daijson::Value::NUMBER || m.value->number <= 0)
            return Result::fail(code::BAD_PARAM, path + ": '" + m.key +
                                "' is not a positive limit (triangles, draw_calls, texture_mb, gpu_ms)");
        *limit->value = m.value->number;
    }
    has_budget_ = true;
    return Result();
}

double PerfProbe::gpu_median() const {
    if (gpu_ms_.empty()) return 0;
    std::vector<double> sorted = gpu_ms_;
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 2, sorted.end());
    return sorted[sorted.size() / 2];
}

std::vector<std::string> PerfProbe::over() const {
    std::vector<std::string> lines;
    const auto judge = [&](const char *what, const Peak &peak, double limit) {
        if (limit > 0 && peak.value > limit) lines.push_back(over_text(what, peak.value, limit, peak.tick));
    };
    judge("triangles", triangles_, max_triangles_);
    judge("draw_calls", draw_calls_, max_draw_calls_);
    judge("texture_mb", texture_mb_, max_texture_mb_);
    if (max_gpu_ms_ > 0 && sampled() && !software_renderer(daigame::renderer()) && gpu_median() > max_gpu_ms_)
        lines.push_back(over_text("gpu_ms", gpu_median(), max_gpu_ms_, current_tick()));
    return lines;
}

// Says what was not judged, so an empty "over" is never mistaken for a pass.
Json PerfProbe::verdict() const {
    Json lines = Json::array(), skipped = Json::array();
    for (const std::string &line : over()) lines.push(line);
    if (!sampled()) skipped.push("all: no renderer");
    else if (max_gpu_ms_ > 0 && software_renderer(daigame::renderer())) skipped.push("gpu_ms: software renderer");
    Json out = Json::object();
    out.set("over", lines).set("skipped", skipped);
    return out;
}

void PerfProbe::describe(Json &out) const {
    out.set("triangles", triangles_.value).set("draw_calls", draw_calls_.value)
       .set("texture_mb", texture_mb_.value).set("gpu_ms", gpu_median());
    if (has_budget_) out.set("budget", verdict());
}

}  // namespace daiagent
