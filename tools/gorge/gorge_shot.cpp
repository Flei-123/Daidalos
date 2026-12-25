// Renders the gorge test view and reports what it cost.
//
//   gorge_shot <out.png> [width height frames low|medium|high]

#include "gorge_scene.hpp"

#include "dai_scatter.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

dai_quality parse_quality(const char *name) {
    if (std::strcmp(name, "low") == 0) return DAI_QUALITY_LOW;
    if (std::strcmp(name, "high") == 0) return DAI_QUALITY_HIGH;
    return DAI_QUALITY_MEDIUM;
}

const float kMetresPerFrame = 0.33f;   // 20 m/s at 60 frames per second

// Renders one warm up frame plus `frames` measured ones and prints the cost.
// The last frame stays in the renderer, at travel 0 when the camera is still.
bool measure(dai_renderer *r, const gorge::Scene &scene, const char *label, float step, int frames) {
    double total = 0, worst = 0;
    for (int i = 0; i <= frames; ++i) {
        gorge::set_view(r, scene, step * (float)i);
        if (dai_render_frame(r, scene.instances.data(), (uint32_t)scene.instances.size()) != DAI_OK) {
            std::fprintf(stderr, "frame failed: %s\n", dai_render_last_error(r));
            return false;
        }
        if (i == 0) continue;
        total += dai_render_last_ms(r);
        if (dai_render_last_ms(r) > worst) worst = dai_render_last_ms(r);
    }
    std::printf("%-6s %.2f ms/frame (worst %.2f), %u draws, %u triangles, %u instances and %u scattered copies visible\n", label,
                total / (frames > 0 ? frames : 1), worst, dai_render_last_draws(r), dai_render_last_triangles(r),
                dai_render_last_visible(r), dai_render_last_scattered(r, nullptr));
    return true;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: gorge_shot <out.png> [width height frames low|medium|high]\n");
        return 2;
    }
    dai_render_desc desc = {};
    desc.width = argc > 3 ? (uint32_t)std::atoi(argv[2]) : 1280;
    desc.height = argc > 3 ? (uint32_t)std::atoi(argv[3]) : 720;
    desc.msaa = 4;
    int frames = argc > 4 ? std::atoi(argv[4]) : 3;

    char err[256] = {0};
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::fprintf(stderr, "renderer: %s\n", err); return 1; }
    dai_render_quality(r, parse_quality(argc > 5 ? argv[5] : "medium"));
    gorge::Scene scene = gorge::build(r);

    std::printf("device %s, %ux%u msaa4, %d frames each\n", dai_render_device_name(r), desc.width, desc.height,
                frames);
    // a still camera reuses the cached shadow maps, a flying one does not
    bool ok = measure(r, scene, "flying", kMetresPerFrame, frames) &&
              measure(r, scene, "still", 0.0f, frames);
    if (!ok) return 1;
    ok = dai_render_write_png(r, argv[1]) == DAI_OK;
    dai_render_destroy(r);
    return ok ? 0 : 1;
}
