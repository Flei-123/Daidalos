// How long the GPU worked on a frame, pass by pass: one timestamp at the start
// and one after every pass. A pass owns everything since the mark before it, so
// the passes add up to the frame.

#include "rhi_vulkan_resolution.hpp"

#include <algorithm>
#include <cstring>

void vk_timing_init(dai_renderer *r, uint32_t valid_bits, float ns_per_tick) {
    r->timestamp_ms = valid_bits ? (double)ns_per_tick * 1e-6 : 0.0;
    r->timestamp_mask = valid_bits >= 64 ? ~0ULL : (1ULL << valid_bits) - 1;
}

void vk_timing_create(dai_renderer *r, GpuTimer *t) {
    if (r->timestamp_ms <= 0.0) return;
    VkQueryPoolCreateInfo qc{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
    qc.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qc.queryCount = MAX_GPU_PASSES + 1;
    if (vkCreateQueryPool(r->dev, &qc, nullptr, &t->pool) != VK_SUCCESS) t->pool = VK_NULL_HANDLE;
}

void vk_timing_begin(dai_renderer *r) {
    GpuTimer &t = r->frame->timer;
    t.count = 0;
    t.side_view = r->side_view;
    if (!t.pool) return;
    vkCmdResetQueryPool(r->cmd, t.pool, 0, MAX_GPU_PASSES + 1);
    // ALL_COMMANDS: the clock starts when the frame before has left the GPU
    vkCmdWriteTimestamp2(r->cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, t.pool, 0);
}

void vk_timing_mark(dai_renderer *r, const char *pass) {
    vk_trace_mark(r, r->cmd, pass);
    GpuTimer &t = r->frame->timer;
    if (!t.pool || t.count == MAX_GPU_PASSES) return;
    t.names[t.count++] = pass;
    vkCmdWriteTimestamp2(r->cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, t.pool, t.count);
}

void vk_timing_collect(dai_renderer *r, const GpuTimer &t) {
    if (!t.side_view) {
        r->last_gpu_ms = -1.0;
        r->last_passes.clear();
    }
    if (!t.pool || !t.count) return;
    uint64_t at[MAX_GPU_PASSES + 1] = {};
    if (vkGetQueryPoolResults(r->dev, t.pool, 0, t.count + 1, sizeof(at), at, sizeof(at[0]),
                              VK_QUERY_RESULT_64_BIT) != VK_SUCCESS) return;
    // masked, so a counter that wrapped in between still gives the difference
    const auto since = [&](uint32_t from, uint32_t to) {
        return (double)((at[to] - at[from]) & r->timestamp_mask) * r->timestamp_ms;
    };
    if (t.side_view) {
        r->side_gpu_ms += since(0, t.count);
        return;
    }
    r->last_gpu_ms = since(0, t.count) + r->side_gpu_ms;
    // a pass may come up twice: glass in the middle of the scene
    for (uint32_t i = 0; i < t.count; ++i) {
        const auto known = std::find_if(r->last_passes.begin(), r->last_passes.end(),
                                        [&](const auto &p) { return !std::strcmp(p.name, t.names[i]); });
        if (known != r->last_passes.end()) known->ms += since(i, i + 1);
        else r->last_passes.push_back({ t.names[i], since(i, i + 1) });
    }
    if (r->side_gpu_ms > 0.0) r->last_passes.push_back({ "screens", r->side_gpu_ms });
    r->side_gpu_ms = 0.0;
    if (std::any_of(t.names, t.names + t.count, [](const char *name) { return !std::strcmp(name, "scene"); }))
        vk_resolution_learn(r, r->last_gpu_ms);
}

void vk_timing_destroy(dai_renderer *r, GpuTimer *t) {
    if (t->pool) vkDestroyQueryPool(r->dev, t->pool, nullptr);
    *t = GpuTimer{};
}

extern "C" double dai_render_last_gpu_ms(dai_renderer *r) { return r ? r->last_gpu_ms : -1.0; }

extern "C" const char *dai_render_gpu_pass(dai_renderer *r, uint32_t index, double *ms) {
    if (!r || index >= r->last_passes.size()) return nullptr;
    if (ms) *ms = r->last_passes[index].ms;
    return r->last_passes[index].name;
}
