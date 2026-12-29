// What a scene costs, and the limits it must stay under: one measurement for
// `perf` and for the playtest bot.
#ifndef DAI_AGENT_PERF_PROBE_HPP
#define DAI_AGENT_PERF_PROBE_HPP

#include "frame_times.hpp"
#include "session.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace daiagent {

struct Peak {
    double value = 0;
    uint64_t tick = 0;
    void take(double v, uint64_t at) { if (v > value) { value = v; tick = at; } }
};

class PerfProbe {
public:
    // Draws one picture of the running game and records what it took.
    // Draws and samples one picture; from the game's own camera unless given one.
    bool frame(const daigame::Camera *camera = nullptr);
    bool sampled() const { return !times_.empty(); }
    // The limits of <scene>.budget.json next to the scene, if it exists.
    Result load_budget(const SceneRef &ref);
    bool has_budget() const { return has_budget_; }
    // One line per limit of the budget that was broken.
    std::vector<std::string> over() const;
    void describe(Json &out) const;

private:
    Json verdict() const;

    Peak triangles_, shadow_triangles_, draw_calls_, texture_mb_, hidden_, drawn_;
    FrameTimes times_;
    bool has_budget_ = false;
    double max_triangles_ = 0, max_draw_calls_ = 0, max_texture_mb_ = 0, max_gpu_ms_ = 0;
};

}  // namespace daiagent

#endif
