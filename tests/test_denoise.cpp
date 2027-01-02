// Daidalos - the grain of traced rays in a gathered picture (effects `denoise`).
//
//   DAI_SHADER_DIR=shaders ./build/test_denoise
//
//   [1] rough metal mirroring a small lamp is much nearer to what many rays show,
//       and as bright
//   [2] what no ray makes noisy stays as sharp as it was
//   [3] where there is nothing to tell noise by, nothing is filtered

#include "stage.hpp"
#include "../src/tone_curve.hpp"

using namespace stage;

namespace {

const uint32_t FILM_FRAMES = 8;

double light_sum(const Picture &p) {
    double sum = 0;
    for (double v : p.px) sum += daitone::aces_light(std::pow((float)v / 255, daitone::GAMMA));
    return sum;
}

double error_of(const Picture &p, const Picture &truth) {
    double squares = 0;
    for (size_t i = 0; i < p.px.size(); ++i) squares += (p.px[i] - truth.px[i]) * (p.px[i] - truth.px[i]);
    return std::sqrt(squares / (double)p.px.size());
}

// A dull metal floor under a small bright lamp: a ray in a few meets the lamp.
void add_grainy_floor(Stage *s) {
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 5, 0.1f, 5 }, { 0.6f, 0.6f, 0.6f }, s->material(0.35f, 1));
    s->add(DAI_MESH_BOX, { 0, 1.2f, -1 }, { 0.25f, 0.25f, 0.25f }, { 1, 1, 1 }, 0, 12);
    s->look({ 0, 1.5f, 2.5f }, { 0, 0, -0.2f });
}

void check_grain(Stage *s) {
    std::printf("[1] rough metal\n");
    add_grainy_floor(s);
    s->effects("reflections=on reflection_rays=16 denoise=off");
    const Picture truth = s->draw(64);
    s->effects("reflections=on denoise=off");
    const Picture grainy = s->draw(FILM_FRAMES);
    s->effects("reflections=on");
    const Picture calm = s->draw(FILM_FRAMES);
    const double before = error_of(grainy, truth), after = error_of(calm, truth);
    const double light = light_sum(calm) / light_sum(truth);
    std::printf("    off the truth: %.2f levels, filtered %.2f; light %.3f\n", before, after, light);
    CHECK(before > 4, "no grain to take out: %.2f", before);
    CHECK(after < before * 0.6, "%.2f levels off, without the filter %.2f", after, before);
    CHECK(light > 0.93 && light < 1.07, "%.3f of the light", light);
}

void check_detail(Stage *s) {
    std::printf("[2] edges without noise\n");
    s->things.clear();
    for (int i = -4; i <= 4; ++i)       // thin glowing bars, as print on a key
        s->add(DAI_MESH_BOX, { 0.12f * i, 0, 0 }, { 0.02f, 0.4f, 0.01f }, { 1, 1, 1 }, 0, 0.6f);
    s->look({ 0, 0, 2 }, { 0, 0, 0 });
    s->effects("reflections=on denoise=off");
    const Picture truth = s->draw(64), plain = s->draw(FILM_FRAMES);
    s->effects("reflections=on");
    const Picture filtered = s->draw(FILM_FRAMES);
    // the frames' shift inside the pixel looks like noise to a filter that does not allow for it
    const double before = error_of(plain, truth), after = error_of(filtered, truth);
    std::printf("    off the truth: %.2f levels, filtered %.2f\n", before, after);
    CHECK(after < before * 1.1, "%.2f levels off, without the filter %.2f", after, before);
}

void check_untouched(Stage *s) {
    std::printf("[3] nothing to go by\n");
    add_grainy_floor(s);
    const struct { const char *rays; uint32_t frames; const char *why; } cases[] = {
        { "reflections=on", FILM_FRAMES - 1, "too few frames" },
        { "reflections=off", FILM_FRAMES, "no rays" },
    };
    for (const auto &c : cases) {
        s->effects(std::string(c.rays) + " denoise=off");
        const Picture plain = s->draw(c.frames);
        s->effects(c.rays);
        CHECK(greatest_difference(plain, s->draw(c.frames)) == 0, "filtered with %s", c.why);
    }
}

} // namespace

int main() {
    Stage s;
    if (!s.open()) return 1;
    check_grain(&s);
    check_detail(&s);
    check_untouched(&s);
    dai_render_destroy(s.r);
    return finish("denoise");
}
