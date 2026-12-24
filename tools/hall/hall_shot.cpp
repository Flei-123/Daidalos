// Renders the hall and reports what it cost.
//
//   hall_shot <out.png|-> [--size WxH] [--frames N] [--walk] [--effects "quality=high occlusion=gtao"]
//
// The text after --effects is what dai_effects_parse() reads; without it every
// effect is off. --walk moves the camera, so no shadow map can be reused.

#include "hall_scene.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

struct Options {
    const char *out = nullptr;
    const char *effects = "";
    uint32_t width = 1280, height = 720;
    int frames = 16;
    bool walk = false;
};

bool parse(int argc, char **argv, Options *o) {
    if (argc < 2) return false;
    o->out = argv[1];
    for (int i = 2; i < argc; ++i) {
        const bool has_value = i + 1 < argc;
        if (!std::strcmp(argv[i], "--walk")) o->walk = true;
        else if (!std::strcmp(argv[i], "--effects") && has_value) o->effects = argv[++i];
        else if (!std::strcmp(argv[i], "--frames") && has_value) o->frames = std::max(1, std::atoi(argv[++i]));
        else if (!std::strcmp(argv[i], "--size") && has_value) {
            if (std::sscanf(argv[++i], "%ux%u", &o->width, &o->height) != 2) return false;
        } else return false;
    }
    return true;
}

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}

bool render(dai_renderer *r, const Options &o) {
    const float kWalkPerFrame = 0.02f;
    hall::Scene scene = hall::build(r);
    hall::set_view(r, &scene);
    if (!hall::take_reflections(r, scene)) {
        std::fprintf(stderr, "reflections failed: %s\n", dai_render_last_error(r));
        return false;
    }
    std::vector<double> gpu, all;
    for (int i = 0; i <= o.frames; ++i) {
        hall::set_view(r, &scene, o.walk ? kWalkPerFrame * (float)(i % 120) : 0.0f);
        if (dai_render_frame(r, scene.instances.data(), (uint32_t)scene.instances.size()) != DAI_OK) {
            std::fprintf(stderr, "frame failed: %s\n", dai_render_last_error(r));
            return false;
        }
        if (i == 0) continue;       // creates the effect targets
        gpu.push_back(dai_render_last_gpu_ms(r));
        all.push_back(dai_render_last_ms(r));
    }
    std::printf("gpu %.3f ms  frame %.3f ms  (median of %d)  %s\n", median(gpu), median(all), o.frames, o.effects);
    return std::strcmp(o.out, "-") == 0 || dai_render_write_png(r, o.out) == DAI_OK;
}

} // namespace

int main(int argc, char **argv) {
    Options o;
    if (!parse(argc, argv, &o)) {
        std::fprintf(stderr, "usage: hall_shot <out.png|-> [--size WxH] [--frames N] [--walk] [--effects \"...\"]\n");
        return 2;
    }
    char err[256] = { 0 };
    dai_effects effects = {};
    int quality = DAI_QUALITY_MEDIUM;
    if (!dai_effects_parse(o.effects, &effects, &quality, err, sizeof(err))) {
        std::fprintf(stderr, "effects: %s\n", err);
        return 2;
    }
    dai_render_desc desc = {};
    desc.width = o.width;
    desc.height = o.height;
    desc.msaa = 4;
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::fprintf(stderr, "renderer: %s\n", err); return 1; }
    std::printf("%s %ux%u  ", dai_render_device_name(r), o.width, o.height);
    dai_render_quality(r, quality);
    dai_render_effects(r, &effects);
    const bool ok = render(r, o);
    dai_render_destroy(r);
    return ok ? 0 : 1;
}
