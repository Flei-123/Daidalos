// Renders a project's scene from a fixed camera and reports what it cost.
//
//   scene_shot <project dir> <scene> <out.png|-> --eye X,Y,Z --target X,Y,Z [--fov DEGREES]
//              [--size WxH] [--frames N] [--effects "quality=high bloom=off"]
//
// `dai render.shot` and `dai perf` do this where the agent tool runs. This one
// also runs on Windows, where the real GPUs are.

#include "game.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {

struct Shot {
    daigame::Options game;
    daigame::Camera camera;
    std::string effects;
    const char *out = nullptr;
    int frames = 60;
};

bool read_place(const char *text, dai_vec3 *v) { return std::sscanf(text, "%f,%f,%f", &v->x, &v->y, &v->z) == 3; }

bool parse(int argc, char **argv, Shot *s) {
    if (argc < 4 || argc % 2) return false;
    s->game.project_dir = argv[1];
    s->game.scene = argv[2];
    s->out = argv[3];
    s->game.render = true;
    s->game.width = 1280;
    s->game.height = 720;
    bool eye = false, target = false;
    for (int i = 4; i < argc; i += 2) {
        const std::string name = argv[i];
        const char *value = argv[i + 1];
        if (name == "--eye") eye = read_place(value, &s->camera.eye);
        else if (name == "--target") target = read_place(value, &s->camera.look);
        else if (name == "--fov") s->camera.fov = (float)std::atof(value);
        else if (name == "--frames") s->frames = std::max(1, std::atoi(value));
        else if (name == "--effects") s->effects = value;
        else if (name != "--size" || std::sscanf(value, "%ux%u", &s->game.width, &s->game.height) != 2) return false;
    }
    return eye && target;
}

double median(std::vector<double> v) {
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return v[v.size() / 2];
}

bool fail(const std::string &why) {
    std::fprintf(stderr, "scene_shot: %s\n", why.c_str());
    return false;
}

bool render(const Shot &s) {
    std::string error;
    if (!daigame::start(s.game, &error) || !daigame::override_effects(s.effects, &error)) return fail(error);
    daigame::begin_play();
    dai_renderer *r = daigame::renderer();
    std::vector<double> gpu, all;
    for (int i = 0; i <= s.frames; ++i) {
        if (!daigame::render_frame(s.camera, 1.0f, true)) return fail(dai_render_last_error(r));
        if (i == 0) continue;       // creates the effect targets and takes the reflections
        gpu.push_back(dai_render_last_gpu_ms(r));
        all.push_back(dai_render_last_ms(r));
    }
    std::printf("%s %ux%u  gpu %.3f ms  frame %.3f ms  (median of %d)  %s  %s\n", dai_render_device_name(r),
                dai_render_width(r), dai_render_height(r), median(gpu), median(all), s.frames, s.game.scene.c_str(),
                s.effects.c_str());
    return !std::strcmp(s.out, "-") || dai_render_write_png(r, s.out) == DAI_OK || fail("cannot write the picture");
}

} // namespace

int main(int argc, char **argv) {
    Shot s;
    if (!parse(argc, argv, &s)) {
        std::fprintf(stderr, "usage: scene_shot <project dir> <scene> <out.png|-> --eye X,Y,Z --target X,Y,Z "
                             "[--fov DEGREES] [--size WxH] [--frames N] [--effects \"...\"]\n");
        return 2;
    }
    const bool ok = dai_vfs_mount_dir(s.game.project_dir.c_str(), 0) == DAI_OK ? render(s) : fail("no such project");
    daigame::stop();
    return ok ? 0 : 1;
}
