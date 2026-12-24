// Frame times of terrain and water on a real GPU.
//
//   terrain_bench [OUTDIR] [frames]
//
// Prints one line per case with the median GPU time and writes a picture of
// each, so a number never stands for a frame nobody has seen. 1280x720, 4x MSAA.

#include "dai_render.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

const uint32_t WIDTH = 1280, HEIGHT = 720, SAMPLES = 513, TEXTURE_EDGE = 256;
const float SPACING = 1.0f;
const int WARMUP_FRAMES = 20, DEFAULT_FRAMES = 200;

struct Case { const char *name; int quality; bool water; };

const Case CASES[] = {
    { "terrain_low", DAI_QUALITY_LOW, false },
    { "terrain_medium", DAI_QUALITY_MEDIUM, false },
    { "terrain_high", DAI_QUALITY_HIGH, false },
    { "terrain_water_medium", DAI_QUALITY_MEDIUM, true },
    { "terrain_water_high", DAI_QUALITY_HIGH, true },
};

std::vector<float> hills() {
    std::vector<float> h((size_t)SAMPLES * SAMPLES);
    for (uint32_t z = 0; z < SAMPLES; ++z)
        for (uint32_t x = 0; x < SAMPLES; ++x)
            h[(size_t)z * SAMPLES + x] = 9.0f * std::sin(x * 0.031f) * std::cos(z * 0.027f) +
                                         2.5f * std::sin(x * 0.11f + z * 0.07f) + 4.0f;
    return h;
}

// A speckled picture, so the anisotropic picture sampler has something to do.
dai_texture speckle(dai_renderer *r, unsigned seed) {
    std::vector<uint8_t> px((size_t)TEXTURE_EDGE * TEXTURE_EDGE * 4);
    unsigned s = seed;
    for (size_t i = 0; i < px.size(); i += 4) {
        s = s * 1103515245u + 12345u;
        const uint8_t v = (uint8_t)(150 + (s >> 16) % 106);
        px[i] = px[i + 1] = px[i + 2] = v;
        px[i + 3] = 255;
    }
    return dai_render_texture_create(r, px.data(), TEXTURE_EDGE, TEXTURE_EDGE, DAI_TEXTURE_COLOR_MAP);
}

bool add_terrain(dai_renderer *r, const std::vector<float> &heights) {
    dai_terrain_desc d{};
    d.heights = heights.data();
    d.samples = SAMPLES;
    d.spacing = SPACING;
    d.origin = dai_vec3{ -(SAMPLES - 1) * SPACING * 0.5f, 0, -(SAMPLES - 1) * SPACING * 0.5f };
    const dai_vec3 colors[DAI_TERRAIN_LAYERS] = {
        { 0.16f, 0.30f, 0.10f }, { 0.28f, 0.26f, 0.24f }, { 0.55f, 0.47f, 0.30f }, { 0.24f, 0.36f, 0.12f } };
    for (int i = 0; i < DAI_TERRAIN_LAYERS; ++i) {
        d.layers[i].color = colors[i];
        d.layers[i].texture = speckle(r, 7u + (unsigned)i);
        d.layers[i].tile = 4.0f;
    }
    d.shore_height = 0.8f;
    return dai_render_terrain(r, &d) == DAI_OK;
}

void set_water(dai_renderer *r, bool on, float time) {
    if (!on) { dai_render_water(r, nullptr); return; }
    dai_water_desc w{};
    w.level = 0.0f;
    w.min_x = w.min_z = -256.0f;
    w.max_x = w.max_z = 256.0f;
    w.shallow_color = dai_vec3{ 0.10f, 0.35f, 0.35f };
    w.deep_color = dai_vec3{ 0.02f, 0.08f, 0.14f };
    w.ripple_strength = 0.6f;
    w.time = time;
    dai_render_water(r, &w);
}

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    return v.empty() ? 0.0 : v[v.size() / 2];
}

bool run_case(dai_renderer *r, const Case &c, int frames, const std::string &outdir) {
    dai_render_quality(r, c.quality);
    std::vector<double> gpu;
    for (int f = 0; f < WARMUP_FRAMES + frames; ++f) {
        set_water(r, c.water, f / 60.0f);
        if (dai_render_frame(r, nullptr, 0) != DAI_OK) return false;
        if (f >= WARMUP_FRAMES) gpu.push_back(dai_render_last_gpu_ms(r));
    }
    const std::string picture = outdir + "/" + c.name + ".png";
    if (dai_render_write_png(r, picture.c_str()) != DAI_OK) return false;
    std::printf("%-22s gpu_ms median %.3f\n", c.name, median(gpu));
    std::fflush(stdout);
    return true;
}

}  // namespace

int main(int argc, char **argv) {
    const std::string outdir = argc > 1 ? argv[1] : ".";
    const int frames = argc > 2 ? std::atoi(argv[2]) : DEFAULT_FRAMES;
    dai_render_desc desc{};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    desc.msaa = 4;
    char err[512] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("renderer failed: %s\n", err); return 1; }
    std::printf("device: %s, %ux%u, %d frames per case\n", dai_render_device_name(r), WIDTH, HEIGHT, frames);
    dai_render_camera(r, dai_vec3{ 0, 26, 90 }, dai_vec3{ 0, 2, 0 }, dai_vec3{ 0, 1, 0 }, 60, 0.1f, 600);
    if (!add_terrain(r, hills())) { std::printf("terrain: %s\n", dai_render_last_error(r)); return 1; }
    bool ok = true;
    for (const Case &c : CASES) ok = run_case(r, c, frames, outdir) && ok;
    dai_render_destroy(r);
    return ok ? 0 : 1;
}
