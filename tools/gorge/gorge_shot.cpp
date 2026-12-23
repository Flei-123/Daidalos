// Renders the gorge test view and reports what it cost.
//
//   gorge_shot <out.png> [width height frames]

#include "gorge_scene.hpp"

#include <cstdio>
#include <cstdlib>

int main(int argc, char **argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: gorge_shot <out.png> [width height frames]\n");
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
    gorge::Scene scene = gorge::build(r);

    double total = 0;
    for (int i = 0; i <= frames; ++i) {
        gorge::set_view(r, scene);
        if (dai_render_frame(r, scene.instances.data(), (uint32_t)scene.instances.size()) != DAI_OK) {
            std::fprintf(stderr, "frame failed: %s\n", dai_render_last_error(r));
            return 1;
        }
        if (i > 0) total += dai_render_last_ms(r);   // the first frame fills the shadow cache
    }
    std::printf("device %s\n%ux%u msaa4: %.2f ms/frame over %d frames, %u draws, %u triangles, %u instances visible\n",
                dai_render_device_name(r), desc.width, desc.height, total / (frames > 0 ? frames : 1),
                frames, dai_render_last_draws(r), dai_render_last_triangles(r),
                dai_render_last_visible(r));
    bool ok = dai_render_write_png(r, argv[1]) == DAI_OK;
    dai_render_destroy(r);
    return ok ? 0 : 1;
}
