// Builds a model recipe and photographs the exported .glb through the engine's
// own importer and renderer, so the pictures also prove the round trip.
//
//   DAI_SHADER_DIR=shaders ./build/model_shot RECIPE.json|MODEL.glb OUTDIR [W] [H] [X Y Z RADIUS]
//
// The last four frame a detail instead of the whole model.
//
// Writes OUTDIR/<name>.glb, <name>.report.json, <name>_view<N>.png from four
// sides plus above, and <name>_clip<N>.png frames of the first animation.

#include "dai_gltf.h"
#include "dai_modelling.h"
#include "dai_render.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

const float kFov = 32.0f;
const int kClipFrames = 4;

struct View {
    float yaw, pitch;   /* degrees around Y from +Z, and above the horizon */
};
const View kViews[] = { { 30, 12 }, { 100, 5 }, { 200, 18 }, { 320, 8 }, { 45, 55 } };

struct Stage {
    dai_renderer *renderer = nullptr;
    dai_model    *model = nullptr;
    dai_vec3      centre{ 0, 0, 0 };
    float         radius = 1, floor = 0;
    dai_vec3      half{ 0, 0, 0 };   /* bounding box, zero when framing a detail */
    uint32_t      joints = 0;
};

std::string read_text(const char *path) {
    std::string out;
    if (FILE *f = std::fopen(path, "rb")) {
        char chunk[4096];
        size_t n;
        while ((n = std::fread(chunk, 1, sizeof(chunk), f)) > 0) out.append(chunk, n);
        std::fclose(f);
    }
    return out;
}

std::string stem_of(const std::string &path) {
    const size_t slash = path.find_last_of('/'), from = slash == std::string::npos ? 0 : slash + 1;
    const size_t dot = path.find_last_of('.');
    return path.substr(from, dot == std::string::npos || dot < from ? std::string::npos : dot - from);
}

bool build(const char *recipe_path, const std::string &glb, const std::string &report_path) {
    const std::string recipe = read_text(recipe_path);
    char err[512] = { 0 };
    char *report = nullptr;
    if (dai_modelling_build(recipe.c_str(), recipe.size(), glb.c_str(), &report, err, sizeof(err)) != DAI_OK) {
        std::fprintf(stderr, "build failed: %s\n", err);
        return false;
    }
    if (FILE *f = std::fopen(report_path.c_str(), "wb")) {
        std::fputs(report, f);
        std::fclose(f);
    }
    dai_modelling_free(report);
    return true;
}

void light(Stage &s) {
    dai_renderer *r = s.renderer;
    dai_render_sun(r, dai_vec3{ 0.45f, 0.75f, 0.5f }, dai_vec3{ 1.0f, 0.95f, 0.86f }, 1.7f);
    dai_render_ambient(r, dai_vec3{ 0.55f, 0.66f, 0.85f }, dai_vec3{ 0.28f, 0.24f, 0.2f }, 0.6f);
    dai_render_sky(r, 0);
    dai_render_clear_color(r, 0.32f, 0.38f, 0.46f);
    dai_render_fog(r, 0.0f, dai_vec3{ 0, 0, 0 });
    dai_render_exposure(r, 1.0f);
    dai_render_shadow_extent(r, s.radius * 1.6f);
}

/* The nearest distance at which every corner of the box is inside the frame. */
float framing_distance(const Stage &s, float yaw, float pitch, float aspect) {
    const float tan_v = std::tan(kFov * 3.14159265f / 360), tan_h = tan_v * aspect;
    if (s.half.x <= 0) return s.radius / std::sin(kFov * 3.14159265f / 360) * 1.1f;
    const float back[3] = { std::sin(yaw) * std::cos(pitch), std::sin(pitch), std::cos(yaw) * std::cos(pitch) };
    const float right[3] = { std::cos(yaw), 0, -std::sin(yaw) };
    const float up[3] = { -std::sin(yaw) * std::sin(pitch), std::cos(pitch), -std::cos(yaw) * std::sin(pitch) };
    float distance = 0;
    for (int corner = 0; corner < 8; ++corner) {
        const float c[3] = { corner & 1 ? s.half.x : -s.half.x, corner & 2 ? s.half.y : -s.half.y,
                             corner & 4 ? s.half.z : -s.half.z };
        const float near = c[0] * back[0] + c[1] * back[1] + c[2] * back[2];
        const float x = std::fabs(c[0] * right[0] + c[2] * right[2]);
        const float y = std::fabs(c[0] * up[0] + c[1] * up[1] + c[2] * up[2]);
        distance = std::max({ distance, x / tan_h + near, y / tan_v + near });
    }
    return distance * 1.04f;
}

void shoot(Stage &s, const View &view, int clip, float time, const std::string &path) {
    const float yaw = view.yaw * 3.14159265f / 180, pitch = view.pitch * 3.14159265f / 180;
    const float aspect = float(dai_render_width(s.renderer)) / float(dai_render_height(s.renderer));
    const float distance = framing_distance(s, yaw, pitch, aspect);
    const dai_vec3 eye{ s.centre.x + distance * std::sin(yaw) * std::cos(pitch),
                        s.centre.y + distance * std::sin(pitch),
                        s.centre.z + distance * std::cos(yaw) * std::cos(pitch) };
    dai_render_camera(s.renderer, eye, s.centre, dai_vec3{ 0, 1, 0 }, kFov, s.radius * 0.02f, distance * 6);
    if (s.joints) {
        std::vector<float> matrices(size_t(s.joints) * 16);
        const uint32_t n = dai_model_pose(s.model, clip, time, matrices.data(), s.joints);
        dai_render_joints(s.renderer, matrices.data(), n);
    }
    std::vector<dai_render_instance> list(64);
    uint32_t n = dai_model_instances(s.model, list.data(), uint32_t(list.size()), dai_vec3{ 0, 0, 0 },
                                     dai_quat{ 0, 0, 0, 1 }, 1.0f);
    dai_render_instance ground{};
    ground.position = dai_vec3{ s.centre.x, s.floor, s.centre.z };
    ground.rotation = dai_quat{ 0, 0, 0, 1 };
    ground.scale = dai_vec3{ s.radius * 5, 1, s.radius * 5 };
    ground.color = dai_vec3{ 0.11f, 0.11f, 0.09f };
    ground.mesh = DAI_MESH_PLANE;
    ground.roughness = 1;
    list[n++] = ground;
    dai_render_frame(s.renderer, list.data(), n);
    dai_render_write_png(s.renderer, path.c_str());
}

bool load(Stage &s, const std::string &glb) {
    char err[256] = { 0 };
    s.model = dai_gltf_load(s.renderer, glb.c_str(), err, sizeof(err));
    if (!s.model) {
        std::fprintf(stderr, "load failed: %s\n", err);
        return false;
    }
    const dai_model_info info = dai_model_get_info(s.model);
    const dai_vec3 lo = info.bounds_min, hi = info.bounds_max;
    s.centre = dai_vec3{ (lo.x + hi.x) / 2, (lo.y + hi.y) / 2, (lo.z + hi.z) / 2 };
    const float dx = hi.x - lo.x, dy = hi.y - lo.y, dz = hi.z - lo.z;
    s.half = dai_vec3{ dx / 2, dy / 2, dz / 2 };
    s.radius = 0.5f * std::sqrt(dx * dx + dy * dy + dz * dz);
    s.floor = std::min(0.0f, lo.y);
    s.joints = info.joints;
    std::printf("loaded: %u triangles, %u materials, %u textures, %u joints, %u clips\n", info.triangles,
                info.materials, info.textures, info.joints, info.animations);
    return true;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: model_shot RECIPE.json OUTDIR [W] [H]\n");
        return 2;
    }
    const std::string name = stem_of(argv[1]), out = argv[2];
    const std::string glb = out + "/" + name + ".glb";
    /* a .glb is photographed as it is: imported models can be looked at too */
    const std::string input = argv[1];
    const bool ready = input.size() > 4 && input.compare(input.size() - 4, 4, ".glb") == 0;
    if (!ready && !build(argv[1], glb, out + "/" + name + ".report.json")) return 1;

    dai_render_desc desc{};
    desc.width = argc > 3 ? std::atoi(argv[3]) : 960;
    desc.height = argc > 4 ? std::atoi(argv[4]) : 720;
    desc.msaa = 4;
    desc.shadow_size = 4096;
    char err[256] = { 0 };
    Stage stage;
    stage.renderer = dai_render_create(&desc, err, sizeof(err));
    if (!stage.renderer) {
        std::fprintf(stderr, "renderer unavailable: %s\n", err);
        return 77;
    }
    const bool loaded = load(stage, ready ? input : glb);
    if (loaded) {
        if (argc > 8) {
            stage.centre = dai_vec3{ float(std::atof(argv[5])), float(std::atof(argv[6])), float(std::atof(argv[7])) };
            stage.radius = float(std::atof(argv[8]));
            stage.half = dai_vec3{ 0, 0, 0 };
        }
        light(stage);
        int i = 0;
        for (const View &v : kViews) shoot(stage, v, -1, 0, out + "/" + name + "_view" + std::to_string(i++) + ".png");
        if (dai_model_animation_count(stage.model)) {
            const float duration = dai_model_animation_at(stage.model, 0).duration;
            for (int f = 0; f < kClipFrames; ++f)
                shoot(stage, View{ 15, 10 }, 0, duration * f / kClipFrames,
                      out + "/" + name + "_clip" + std::to_string(f) + ".png");
        }
        dai_model_release(stage.renderer, stage.model);
    }
    dai_render_destroy(stage.renderer);
    return loaded ? 0 : 1;
}
