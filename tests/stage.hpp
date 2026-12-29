// A bare stage for tests that measure light: no sun, no sky, no smoothing, things
// that glow in one colour, and pictures gathered over every noise pattern.
#ifndef DAI_TEST_STAGE_HPP
#define DAI_TEST_STAGE_HPP

#include "dai_render.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace stage {

inline int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++stage::g_pass; } \
    else { ++stage::g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDTH = 128, HEIGHT = 96;
const uint32_t PATTERNS = 16;       // of the renderer's noise

struct Rgb {
    double r = 0, g = 0, b = 0;
    double sum() const { return r + g + b; }
};

struct Picture {
    std::vector<double> px = std::vector<double>((size_t)WIDTH * HEIGHT * 3, 0.0);
    Rgb at(uint32_t x, uint32_t y) const {
        const double *p = &px[((size_t)y * WIDTH + x) * 3];
        return { p[0], p[1], p[2] };
    }
    Rgb middle() const { return at(WIDTH / 2, HEIGHT / 2); }
};

inline dai_quat turn_x(float angle) { return { std::sin(angle / 2), 0, 0, std::cos(angle / 2) }; }

class Stage {
public:
    dai_renderer *r = nullptr;
    std::vector<dai_render_instance> things;
    std::vector<dai_light> lamps;

    bool open(bool fine_light = false) {
        dai_render_desc desc = {};
        desc.width = WIDTH;
        desc.height = HEIGHT;
        desc.fine_light = fine_light;
        desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
        char err[256] = { 0 };
        r = dai_render_create(&desc, err, sizeof(err));
        if (!r) { std::printf("renderer: %s\n", err); return false; }
        dai_render_sun(r, { 0, 1, 0 }, { 1, 1, 1 }, 0);
        dai_render_ambient(r, { 0, 0, 0 }, { 0, 0, 0 }, 0);
        dai_render_fog(r, 0, { 0, 0, 0 });
        dai_render_sky(r, 0);
        dai_render_clear_color(r, 0, 0, 0);
        dai_render_exposure(r, 1);
        return true;
    }

    dai_material material(float roughness, float metallic, float cutoff = 0, dai_texture picture = 0) {
        dai_material_desc d = dai_material_desc_default();
        d.roughness = roughness;
        d.metallic = metallic;
        d.alpha_cutoff = cutoff;
        d.base_color_tex = picture;
        return dai_render_material_create(r, &d);
    }

    // `half` as the renderer takes it: half extents of a box, radius of a sphere.
    dai_render_instance &add(uint32_t mesh, dai_vec3 at, dai_vec3 half, dai_vec3 color, dai_material material = 0,
                             float emissive = 0) {
        dai_render_instance in = dai_render_instance_default();
        in.mesh = mesh;
        in.position = at;
        in.scale = half;
        in.color = color;
        in.material = material;
        in.emissive = emissive;
        things.push_back(in);
        return things.back();
    }

    void look(dai_vec3 from, dai_vec3 at, float fov = 40) {
        dai_render_camera(r, from, at, { 0, 1, 0 }, fov, 0.05f, 100);
    }

    // On top of a level without any smoothing, glow or bounced light.
    void effects(const std::string &more) {
        dai_effects fx = {};
        int quality = DAI_QUALITY_MEDIUM;
        char err[128] = { 0 };
        const std::string text = "quality=ultra occlusion=off antialias=off bloom=off light_shafts=off bounce=off " + more;
        CHECK(dai_effects_parse(text.c_str(), &fx, &quality, err, sizeof(err)), "%s", err);
        dai_render_quality(r, quality);
        dai_render_effects(r, &fx);
    }

    // `before` may change the scene for each frame.
    Picture draw(uint32_t patterns = PATTERNS, const std::function<void(uint32_t)> &before = nullptr) {
        for (uint32_t i = 0; i < patterns; ++i) {
            if (before) before(i);
            dai_render_gather(r, i, patterns);
            render(dai_render_frame);
        }
        dai_render_gather(r, 0, 1);
        return shown();
    }

    // As a photo is taken, by the renderer's own average over time.
    Picture still() {
        render(dai_render_still);
        return shown();
    }

private:
    void render(dai_result (*how)(dai_renderer *, const dai_render_instance *, uint32_t)) {
        dai_render_lights(r, lamps.data(), (uint32_t)lamps.size());
        CHECK(how(r, things.data(), (uint32_t)things.size()) == DAI_OK, "frame: %s", dai_render_last_error(r));
    }

    Picture shown() {
        std::vector<uint8_t> px((size_t)WIDTH * HEIGHT * 4);
        CHECK(dai_render_readback(r, px.data(), px.size()) == DAI_OK, "readback: %s", dai_render_last_error(r));
        Picture p;
        for (size_t i = 0; i < px.size() / 4; ++i)
            for (size_t c = 0; c < 3; ++c) p.px[i * 3 + c] = px[i * 4 + c];
        return p;
    }
};

inline double greatest_difference(const Picture &a, const Picture &b) {
    double most = 0;
    for (size_t i = 0; i < a.px.size(); ++i) most = std::max(most, std::fabs(a.px[i] - b.px[i]));
    return most;
}

// Pixels in which a value climbs from a quarter to three quarters of its way.
inline double edge_width(const std::vector<double> &line) {
    double low = 1e9, high = -1e9;
    for (double v : line) { low = std::min(low, v); high = std::max(high, v); }
    int inside = 0;
    for (double v : line) inside += v > low + 0.25 * (high - low) && v < low + 0.75 * (high - low);
    return inside;
}

inline int finish(const char *name) {
    std::printf("\n%s: %d passed, %d failed\n", name, g_pass, g_fail);
    return g_fail ? 1 : 0;
}

} // namespace stage

#endif
