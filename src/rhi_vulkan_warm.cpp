// Building ahead of play: everything the loaded scene can ask for is queued at once and
// compiled on worker threads while the host shows a loading picture.

#include "dai_particles.h"
#include "rhi_vulkan_bounce.hpp"
#include "rhi_vulkan_effects.hpp"
#include "rhi_vulkan_frame.hpp"
#include "rhi_vulkan_motion.hpp"
#include "rhi_vulkan_particles.hpp"
#include "rhi_vulkan_pipeline_cache.hpp"
#include "rhi_vulkan_rays.hpp"
#include "rhi_vulkan_reflection_probes.hpp"
#include "rhi_vulkan_side_view.hpp"
#include "rhi_vulkan_terrain.hpp"
#include "rhi_vulkan_underwater.hpp"
#include "rhi_vulkan_water.hpp"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <thread>

struct dai_warm {
    std::vector<PipelineJob> jobs;
    std::atomic<uint32_t> next{ 0 }, done{ 0 };
    std::atomic<bool> failed{ false };
    std::vector<std::thread> workers;
};

#ifdef __EMSCRIPTEN__
#include "webgpu/pipelines_web.hpp"
#include <emscripten.h>
#endif

namespace {

const uint32_t MOST_WORKERS = 16;   // drivers stop gaining long before

// Pipelines that are otherwise made by the frame that first needs them.
void queue_late_passes(dai_renderer *r) {
    // Always: a switched off emitter cannot be told apart from none (`emitter` is its switch),
    // and painting on the first puff holds that picture up.
    dai_render_particles_expect(r, DAI_BLEND_SMOKE);
    dai_render_particles_expect(r, DAI_BLEND_FLAME);
    if (vk_effects_prepare(r) && vk_effects_ensure(r)) vk_motion_build(r);
    if (vk_bounce_active(r)) vk_bounce_ensure(r);
    vk_water_make(r);
    vk_kept_sky_ensure(r);
    vk_terrain_make_pipelines(r);
    vk_underwater_ensure(r);
    vk_side_view_ensure(r);
    vk_reflection_filter_ensure(r);
}

void queue_variants(dai_renderer *r) {
    const uint32_t state = vk_state_pass_bits(r)
                         | (vk_rays_active(r) ? SCENE_RAYS : 0)
                         | (vk_bounce_active(r) ? SCENE_BAKED_LIGHT | SCENE_LIVE_PROBES : 0);
    // Mirrors are drawn without rays, reflection boxes being taken without rays and bounce,
    // screens also without painted sky and air (vk side view). A pass listed twice is queued once.
    const uint32_t plain = vk_state_pass_bits(r);
    const uint32_t passes[] = { state, state & ~SCENE_RAYS, plain, plain & ~(SCENE_PAINTED_SKY | SCENE_KEPT_SKY | SCENE_AIR) };
    for (ScenePipeline *pipe : r->scene_pipelines) {
        const std::vector<uint32_t> looks = vk_material_looks(r, pipe->looks);
        for (const uint32_t pass : passes)
            for (const uint32_t look : looks) {
                vk_request_scene_variant(r, pipe, (pass | look) & pipe->reads);
                if (pipe->optional) vk_request_scene_variant(r, pipe, (pass | look | pipe->optional) & pipe->reads);
            }
    }
}

// False: nothing was left to build.
bool build_next(dai_renderer *r, dai_warm *warm) {
    const uint32_t i = warm->next++;
    if (i >= warm->jobs.size()) return false;
    PipelineJob &job = warm->jobs[i];
    job.spec.binds = job.binds.data();
    job.spec.attrs = job.attrs.data();
    if (!vk_build_pipeline_now(r, job.spec, job.out)) {
        std::fprintf(stderr, "pipeline warm up: cannot build %s\n", job.spec.frag ? job.spec.frag : job.spec.vert);
        *job.out = VK_NULL_HANDLE;
        warm->failed = true;
    }
    ++warm->done;
    return true;
}

void work(dai_renderer *r, dai_warm *warm) {
    while (build_next(r, warm)) {}
}

uint32_t worker_count(size_t jobs) {
#ifdef __EMSCRIPTEN__
    return 0;       // a browser gives its GPU device to the main thread only: the poll builds
#else
    const uint32_t cores = std::max(2u, std::thread::hardware_concurrency());
    // two left free: the thread that keeps the loading picture moving must not wait for a core
    return std::min({ std::max(cores, 3u) - 2, MOST_WORKERS, (uint32_t)jobs });
#endif
}

} // namespace

extern "C" void dai_render_warm_begin(dai_renderer *r) {
    if (!r || r->warm) return;
    r->warm = new dai_warm();
    r->pipeline_queue = &r->warm->jobs;
    queue_late_passes(r);
    queue_variants(r);
    r->pipeline_queue = nullptr;
    const uint32_t workers = worker_count(r->warm->jobs.size());
    for (uint32_t i = 0; i < workers; ++i) r->warm->workers.emplace_back(work, r, r->warm);
}

extern "C" int dai_render_warm_poll(dai_renderer *r, uint32_t *done, uint32_t *total) {
    dai_warm *warm = r ? r->warm : nullptr;
#ifdef __EMSCRIPTEN__
    // all at once: the browser compiles them side by side and answers later
    if (warm) work(r, warm);
    const uint32_t pending = daiweb::pipelines_pending();
    if (pending) emscripten_sleep(4);       // answers only arrive while the page has the thread
#else
    // one a call, so the loading picture keeps moving
    if (warm && warm->workers.empty()) build_next(r, warm);
    const uint32_t pending = 0;
#endif
    const uint32_t all = warm ? (uint32_t)warm->jobs.size() : 0;
    uint32_t built = warm ? warm->done.load() : 0;
    built -= std::min(built, pending);
    if (done) *done = built;
    if (total) *total = all;
    if (built < all || (r && !vk_particles_take_expected(r))) return 0;
    vk_warm_end(r);
    return 1;
}

void vk_warm_end(dai_renderer *r) {
    if (!r || !r->warm) return;
    if (r->warm->workers.empty()) work(r, r->warm);
    for (std::thread &worker : r->warm->workers) worker.join();
    const bool built_any = !r->warm->jobs.empty();
    // Effects bind their pipelines unchecked: drop them all, the next frame builds or gives up.
    if (r->warm->failed) vk_effects_destroy(r);
    delete r->warm;
    r->warm = nullptr;
    if (built_any) vk_pipeline_cache_save(r);
}
