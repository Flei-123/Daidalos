// Renders the lake and reports what it cost.
//
//   lake_shot <data folder> <out.png|-> [--view wallpaper|flight] [--time seconds] [--size WxH]
//             [--samples N] [--frames N] [--effects "quality=ultra"]
//
// `--view flight` is the film shot of the reference: its camera, and the pieces of
// the mark that burn at that time. `--samples` averages as many pictures into one, as
// a film does; without it the picture is a photo (dai_render_still).

#include "lake_scene.hpp"
#include "frame_times.hpp"
#include "dai_png.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>

namespace {

struct Options {
    std::string data, out;
    bool flight = false;
    float seconds = 0;
    uint32_t width = 1280, height = 720;
    int samples = 0, frames = 0;
    const char *effects = "quality=high";
};

bool parse(int argc, char **argv, Options *o) {
    if (argc < 3 || argc % 2 == 0) return false;
    o->data = argv[1];
    o->out = argv[2];
    for (int i = 3; i < argc; i += 2) {
        const std::string name = argv[i], value = argv[i + 1];
        if (name == "--view" && (value == "flight" || value == "wallpaper")) o->flight = value == "flight";
        else if (name == "--time") o->seconds = (float)std::atof(value.c_str());
        else if (name == "--samples") o->samples = std::atoi(value.c_str());
        else if (name == "--frames") o->frames = std::atoi(value.c_str());
        else if (name == "--effects") o->effects = argv[i + 1];
        else if (name != "--size" || std::sscanf(value.c_str(), "%ux%u", &o->width, &o->height) != 2) return false;
    }
    return true;
}

float smooth(float value, float low, float high) {
    const float share = std::fmin(std::fmax((value - low) / (high - low), 0.0f), 1.0f);
    return share * share * (3 - 2 * share);
}

// The flight of the reference film: one unbroken move towards the mark.
lake::Camera flight_camera(float t) {
    lake::Camera c;
    c.eye = { 5.0f * smooth(t, 0, 6.2f) - 5.0f * smooth(t, 6.6f, 11) - 1, 1.5f + 0.5f * smooth(t, 0, 6) + 27 * smooth(t, 6.8f, 12),
              -(40 + 10 * t + 0.01145f * t * t * t * t) };
    c.target = { 0, 26 + 5 * smooth(t, 6.5f, 11), -400 };
    c.width_deg = 62;
    c.shift_up = 0;
    c.roll_deg = -3 * smooth(t, 5, 7) + 3 * smooth(t, 7, 10);
    return c;
}

// A piece is dead, flashes when it catches and then burns steadily.
float flight_glow(int piece, float t) {
    const float catches[lake::PIECES] = { 8.5f, 8.0f, 9.0f, 9.5f };
    const float since = t - catches[piece];
    if (since < 0) return 0;
    return std::fmin(since / 0.06f, 1.0f) * (1 + 2.6f * std::exp(-since / 0.16f)) * (1 + 1.6f * smooth(t, 10.2f, 12));
}

class Shot {
public:
    Shot(dai_renderer *renderer, const Options &options, lake::Scene &scene) : r(renderer), o(options), s(scene) {}

    bool take() {
        set_time(o.seconds);
        if (o.samples <= 0) return drawn(dai_render_still) && dai_render_write_png(r, o.out.c_str()) == DAI_OK;
        std::vector<float> sum((size_t)o.width * o.height * 4);
        std::vector<uint8_t> px(sum.size());
        for (int i = 0; i < o.samples; ++i) {
            dai_render_moment(r, (uint32_t)i + 1);
            if (!drawn(dai_render_frame)) return false;
            dai_render_readback(r, px.data(), px.size());
            for (size_t k = 0; k < px.size(); ++k) sum[k] += px[k];
        }
        for (size_t k = 0; k < px.size(); ++k) px[k] = (uint8_t)std::lround(sum[k] / (float)o.samples);
        return daiimg::write_png_rgb(o.out.c_str(), px.data(), o.width, o.height);
    }

    bool measure() {
        FrameTimes times;
        for (int i = 0; i <= o.frames; ++i) {
            set_time(o.seconds + (float)i / 60);
            if (!drawn(dai_render_frame)) return false;
            if (i) times.take(r);       // the first one creates the targets
        }
        std::printf("%s  %u draws %u triangles  ", o.effects, dai_render_last_draws(r), dai_render_last_triangles(r));
        times.print();
        return true;
    }

private:
    void set_time(float seconds) {
        lake::Moment m;
        m.seconds = seconds;
        lake::Camera camera;
        if (o.flight) {
            camera = flight_camera(seconds);
            for (int i = 0; i < lake::PIECES; ++i) m.glow[i] = flight_glow(i, seconds);
        }
        lake::set_moment(r, m, &s);
        lake::set_camera(r, camera, (float)o.width / (float)o.height);
        dai_render_lights(r, s.lights.data(), (uint32_t)s.lights.size());
    }

    bool drawn(dai_result (*draw)(dai_renderer *, const dai_render_instance *, uint32_t)) {
        if (draw(r, s.instances.data(), (uint32_t)s.instances.size()) == DAI_OK) return true;
        std::fprintf(stderr, "frame failed: %s\n", dai_render_last_error(r));
        return false;
    }

    dai_renderer *r;
    const Options &o;
    lake::Scene &s;
};

const float STILL_EXPOSURE = 0.60f, FLIGHT_EXPOSURE = 0.72f;     // the film was exposed 0.4 stops longer than the still

bool run(dai_renderer *r, const Options &o, const lake::Data &data) {
    lake::Scene scene;
    const dai_vec3 boat = o.flight ? dai_vec3{ -8.5f, lake::WATER_LEVEL, -121 } : dai_vec3{ -26, lake::WATER_LEVEL, -168 };
    if (!lake::build(r, data, boat, &scene)) {
        std::fprintf(stderr, "scene: %s\n", dai_render_last_error(r));
        return false;
    }
    dai_render_exposure(r, o.flight ? FLIGHT_EXPOSURE : STILL_EXPOSURE);
    Shot shot(r, o, scene);
    return (o.out == "-" || shot.take()) && (o.frames <= 0 || shot.measure());
}

} // namespace

int main(int argc, char **argv) {
    Options o;
    if (!parse(argc, argv, &o)) {
        std::fprintf(stderr, "usage: lake_shot <data folder> <out.png|-> [--view wallpaper|flight] [--time seconds] [--size WxH]\n"
                             "                 [--samples N] [--frames N] [--effects \"quality=ultra\"]\n");
        return 2;
    }
    char err[256] = { 0 };
    std::string problem;
    dai_effects effects = {};
    int quality = DAI_QUALITY_HIGH;
    lake::Data data;
    if (!dai_effects_parse(o.effects, &effects, &quality, err, sizeof(err))) { std::fprintf(stderr, "effects: %s\n", err); return 2; }
    if (!lake::load(o.data, &data, &problem)) { std::fprintf(stderr, "%s\n", problem.c_str()); return 1; }
    dai_render_desc desc = {};
    desc.width = o.width; desc.height = o.height;
    desc.msaa = 4;
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::fprintf(stderr, "renderer: %s\n", err); return 1; }
    std::printf("%s %ux%u  ", dai_render_device_name(r), o.width, o.height);
    dai_render_quality(r, quality);
    dai_render_effects(r, &effects);
    const bool ok = run(r, o, data);
    dai_render_destroy(r);
    return ok ? 0 : 1;
}
