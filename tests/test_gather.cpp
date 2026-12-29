// Daidalos - one picture gathered from many frames (dai_render_gather), and pictures
// on their way out of the renderer (dai_render_readback_begin).
//
//   DAI_SHADER_DIR=shaders ./build/test_gather
//
//   [1] a resting scene looks as in a single frame, with smooth edges
//   [2] light is averaged as light: what shines half of the time is half as bright
//   [3] a lens is sharp in one plane; before and behind it blurs as the optics say
//   [4] few frames make a lamp out of focus as wide as high
//   [5] pictures come out in the order they went in, while the next are drawn
//   [6] fine light: a blue that gets slowly brighter does so without steps

#include "stage.hpp"
#include "../src/tone_curve.hpp"

#include <algorithm>

using namespace stage;

namespace {

const double PI = 3.14159265358979;

double light_of(double shown) { return daitone::aces_light(std::pow((float)shown / 255, daitone::GAMMA)); }

// Tilted, so that its edges cross the pixels.
void add_tilted_plate(Stage *s) {
    dai_render_instance &plate = s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 0.8f, 0.8f, 0.01f }, { 1, 1, 1 }, 0, 0.5f);
    plate.rotation = { 0, 0, std::sin(0.15f), std::cos(0.15f) };
}

double light_sum(const Picture &p) {
    double sum = 0;
    for (double v : p.px) sum += light_of(v);
    return sum;
}

// Pixels that are neither the thing nor what is behind it.
int half_way(const Picture &p, double full) {
    int count = 0;
    for (size_t i = 0; i < p.px.size(); i += 3) count += p.px[i] > full * 0.1 && p.px[i] < full * 0.9;
    return count;
}

void check_rest(Stage *s) {
    std::printf("[1] a resting scene\n");
    s->things.clear();
    add_tilted_plate(s);
    s->look({ 0, 0, 4 }, { 0, 0, 0 });
    for (const char *glow : { "bloom=off", "bloom=on" }) {
        s->effects(glow);
        const Picture once = s->draw(1), many = s->draw(16);
        const double full = once.middle().r;
        CHECK(std::fabs(many.middle().r - full) <= 1, "%s: %.0f in the middle, one frame %.0f", glow, many.middle().r, full);
        const double light = light_sum(many) / light_sum(once);
        CHECK(light > 0.98 && light < 1.02, "%s: %.3f of the light of one frame", glow, light);
    }
    s->effects("");
    const Picture once = s->draw(1), many = s->draw(16);
    const double full = once.middle().r;
    CHECK(half_way(many, full) > half_way(once, full) + 100, "%d pixels on the edges, one frame %d",
          half_way(many, full), half_way(once, full));
    CHECK(greatest_difference(once, s->draw(1)) == 0, "a frame after it looks different");
}

void check_light(Stage *s) {
    std::printf("[2] half of the time\n");
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { 5, 5, 0.1f }, { 1, 1, 1 }, 0, 0.4f);
    s->look({ 0, 0, 4 }, { 0, 0, 0 });
    s->effects("");
    const double always = light_of(s->draw(8).middle().r);
    const dai_vec3 white = s->things[0].color;
    const auto lit = [&](uint32_t frame) { s->things[0].color = frame % 2 ? white : dai_vec3{ 0, 0, 0 }; };
    const double half = light_of(s->draw(8, lit).middle().r);
    CHECK(std::fabs(half / always - 0.5) < 0.02, "%.3f of the light", half / always);
}

// The radius of the disc a small lamp becomes, from its area.
double blur_radius(Stage *s, float away) {
    const float SMALL = 0.004f;
    s->things.clear();
    s->add(DAI_MESH_SPHERE, { 0, 0, -away }, { SMALL * away, SMALL * away, SMALL * away }, { 1, 1, 1 }, 0, 40);
    const Picture p = s->draw(64);
    double most = 0;
    for (double v : p.px) most = std::max(most, v);
    int inside = 0;
    for (size_t i = 0; i < p.px.size(); i += 3) inside += light_of(p.px[i]) > light_of(most) * 0.5;
    return std::sqrt(inside / PI);
}

void check_lens(Stage *s) {
    std::printf("[3] a real lens\n");
    const float FOV = 40, FOCUS = 3, STOP = 1.0f;
    s->look({ 0, 0, 0 }, { 0, 0, -1 }, FOV);
    char text[96];
    std::snprintf(text, sizeof(text), "depth_of_field=on focus_distance=%g fstop=%g", (double)FOCUS, (double)STOP);
    s->effects(text);
    const double half = std::tan(FOV * PI / 360), focal = DAI_SENSOR_HEIGHT / (2 * half);
    const double sharp = blur_radius(s, FOCUS);
    CHECK(sharp < 2, "%.1f pixels in focus", sharp);
    for (const float away : { 1.0f, 1.5f, 9.0f, 60.0f }) {
        // the opening seen from the other side of the plane in focus, on that plane
        const double on_plane = focal / STOP / 2 * std::fabs(away - FOCUS) / away;
        const double expected = on_plane / (2 * half * FOCUS) * HEIGHT, found = blur_radius(s, away);
        CHECK(std::fabs(found - expected) < 0.2 * expected + 0.7, "at %g m a radius of %.1f pixels, %.1f by the optics",
              (double)away, found, expected);
    }
}

// The width of a lamp out of focus where it is narrowest by where it is widest, 1 = round.
double roundness(Stage *s, uint32_t frames) {
    const int REACH = 16;       // pixels around the middle: the disc and nothing else
    s->things.clear();
    s->add(DAI_MESH_SPHERE, { 0, 0, -9 }, { 0.12f, 0.12f, 0.12f }, { 1, 1, 1 }, 0, 2);
    const Picture p = s->draw(frames);
    double xx = 0, xy = 0, yy = 0;
    for (int py = -REACH; py < REACH; ++py)
        for (int px = -REACH; px < REACH; ++px) {
            const double light = light_of(p.at(WIDTH / 2 + px, HEIGHT / 2 + py).r), x = px + 0.5, y = py + 0.5;
            xx += light * x * x; xy += light * x * y; yy += light * y * y;
        }
    const double middle = (xx + yy) / 2, off = std::hypot((xx - yy) / 2, xy);
    return std::sqrt((middle - off) / (middle + off));
}

void check_round(Stage *s) {
    std::printf("[4] few spots of the lens\n");
    for (const char *stop : { "0.1", "0.3" }) {
        s->effects(std::string("depth_of_field=on focus_distance=3 fstop=") + stop);
        for (const uint32_t frames : { 3u, 4u, 6u, 8u }) {
            const double round = roundness(s, frames);
            CHECK(round > 0.93, "f/%s: a lamp of %u frames is round by %.2f", stop, frames, round);
        }
    }
}

void check_order(Stage *s) {
    std::printf("[5] on their way out\n");
    s->things.clear();
    s->effects("");
    std::vector<uint8_t> px((size_t)WIDTH * HEIGHT * 4);
    CHECK(dai_render_readback_end(s->r, px.data(), px.size()) != DAI_OK, "a picture nobody asked for");
    for (int i = 0; i < DAI_READBACKS; ++i) {
        dai_render_clear_color(s->r, 0.2f * (float)(i + 1), 0, 0);
        dai_render_frame(s->r, nullptr, 0);
        CHECK(dai_render_readback_begin(s->r) == DAI_OK, "picture %d: %s", i, dai_render_last_error(s->r));
    }
    CHECK(dai_render_readback_waiting(s->r) == DAI_READBACKS, "%u on their way", dai_render_readback_waiting(s->r));
    CHECK(dai_render_readback_begin(s->r) != DAI_OK, "one more than there is room for");
    CHECK(dai_render_readback(s->r, px.data(), px.size()) != DAI_OK, "one that jumps the queue");
    for (int i = 0; i < DAI_READBACKS; ++i) {
        CHECK(dai_render_readback_end(s->r, px.data(), px.size()) == DAI_OK, "picture %d", i);
        CHECK(std::abs((int)px[0] - 51 * (i + 1)) <= 1, "picture %d shows %d", i, (int)px[0]);
    }
    CHECK(dai_render_readback_waiting(s->r) == 0, "some are left");
    dai_render_clear_color(s->r, 0, 0, 0);
}

// The largest step between neighbours, while blue light doubles in small steps.
int largest_step(bool fine_light) {
    Stage s;
    if (!s.open(fine_light)) return -1;
    s.add(DAI_MESH_BOX, { 0, 0, 0 }, { 5, 5, 0.1f }, { 0, 0, 1 });
    s.look({ 0, 0, 4 }, { 0, 0, 0 });
    s.effects("");
    int before = -1, largest = 0;
    for (int i = 0; i <= 100; ++i) {
        s.things[0].emissive = 0.1f * std::pow(2.0f, (float)i / 100);
        const int blue = (int)s.draw(1).middle().b;
        if (before >= 0) largest = std::max(largest, std::abs(blue - before));
        before = blue;
    }
    dai_render_destroy(s.r);
    return largest;
}

void check_fine_light() {
    std::printf("[6] fine light\n");
    const int fine = largest_step(true), usual = largest_step(false);
    CHECK(fine == 1, "a step of %d", fine);
    CHECK(usual > 1, "the usual light has none either: %d", usual);
}

} // namespace

int main() {
    Stage s;
    if (!s.open()) return 1;
    check_rest(&s);
    check_light(&s);
    check_lens(&s);
    check_round(&s);
    check_order(&s);
    dai_render_destroy(s.r);
    check_fine_light();
    return finish("gather");
}
