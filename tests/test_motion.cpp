// Daidalos - motion blur (dai_render_motion): what moves is smeared over its way.
//
//   DAI_SHADER_DIR=shaders ./build/test_motion
//
//   [1] a turning camera smears what rests as far as it turns
//   [2] what moves by itself is smeared, and nothing around it
//   [3] what moves along with the camera stays sharp before a smeared background
//   [4] few frames of a gathered picture leave no steps
//   [5] a figure that only bends is smeared too
//   [6] a jump of the camera is a cut

#include "stage.hpp"
#include "../src/tone_curve.hpp"

#include <algorithm>

using namespace stage;

namespace {

const float FAR = 4;            // metres to what is looked at
const float FOV = 40;
const float WAY = 0.32f;        // metres, some ten pixels: longer ones are cut in so small a picture

double light_of(double shown) { return daitone::aces_light(std::pow((float)shown / 255, daitone::GAMMA)); }
double pixels_per_metre() { return HEIGHT / (2 * FAR * std::tan(FOV * 3.14159265 / 360)); }

struct Row {
    std::vector<double> light = std::vector<double>(WIDTH);
    double sum() const {
        double all = 0;
        for (double v : light) all += v;
        return all;
    }
    double most() const { return *std::max_element(light.begin(), light.end()); }
    // Pixels brighter than this part of the brightest.
    int wide(double part = 0.1) const {
        int count = 0;
        for (double v : light) count += v > most() * part;
        return count;
    }
};

// The middle rows together, so that the noise of a single one does not count.
Row middle_of(const Picture &p) {
    const uint32_t ROWS = 24;
    Row row;
    for (uint32_t x = 0; x < WIDTH; ++x)
        for (uint32_t y = 0; y < ROWS; ++y) row.light[x] += light_of(p.at(x, (HEIGHT - ROWS) / 2 + y).r) / ROWS;
    return row;
}

// A bright post in the middle.
void set_post(Stage *s, float half_width = 0.05f) {
    s->things.clear();
    s->add(DAI_MESH_BOX, { 0, 0, 0 }, { half_width, 1.0f, half_width }, { 1, 1, 1 }, 0, 0.8f);
}

void look_aside(Stage *s, float metres) { s->look({ metres, 0, FAR }, { metres, 0, 0 }, FOV); }

// The things moved by `move`, with their way since the frame before smeared by `share`.
Picture draw_moving(Stage *s, float share, const std::function<void()> &move) {
    s->draw(1);
    const std::vector<dai_render_instance> earlier = s->things;
    move();
    dai_render_motion(s->r, earlier.data(), (uint32_t)earlier.size(), share);
    return s->draw(1);
}

void check_camera(Stage *s) {
    std::printf("[1] the camera\n");
    set_post(s);
    look_aside(s, 0);
    const Row sharp = middle_of(s->draw(1));
    for (const float share : { 0.5f, 1.0f }) {
        look_aside(s, -WAY);
        const Row smeared = middle_of(draw_moving(s, share, [&] { look_aside(s, 0); }));
        const double longer = smeared.wide() - sharp.wide(), expected = WAY * share * pixels_per_metre();
        CHECK(std::fabs(longer - expected) < 3, "%.0f pixels longer for a way of %.1f", longer, expected);
        const double light = smeared.sum() / sharp.sum();
        CHECK(std::fabs(light - 1) < 0.08, "%.3f of the light", light);
    }
    look_aside(s, 0);
    const Row rest = middle_of(draw_moving(s, 1, [] {}));
    CHECK(std::fabs(rest.wide() - sharp.wide()) < 1, "smeared at rest: %d pixels, %d", rest.wide(), sharp.wide());
}

void check_things(Stage *s) {
    std::printf("[2] things\n");
    set_post(s);
    s->add(DAI_MESH_BOX, { 1.2f, 0, 0 }, { 0.05f, 1.0f, 0.05f }, { 1, 1, 1 }, 0, 0.8f);     // rests
    look_aside(s, 0);
    const Picture before = s->draw(1);
    s->things[0].position.x = -WAY;
    const Picture after = draw_moving(s, 1, [&] { s->things[0].position.x = 0; });
    const auto half = [](const Picture &p, bool left) {
        Row row = middle_of(p);
        const auto middle = row.light.begin() + WIDTH / 2 + 18;
        if (left) std::fill(middle, row.light.end(), 0.0);
        else std::fill(row.light.begin(), middle, 0.0);
        return row;
    };
    const double longer = half(after, true).wide() - half(before, true).wide(), expected = WAY * pixels_per_metre();
    CHECK(std::fabs(longer - expected) < 3, "%.0f pixels longer for a way of %.1f", longer, expected);
    CHECK(std::fabs(half(after, true).sum() / half(before, true).sum() - 1) < 0.08, "light is lost or made");
    CHECK(half(after, false).wide() == half(before, false).wide(), "what rests beside it is smeared");
}

void check_followed(Stage *s) {
    std::printf("[3] followed\n");
    set_post(s, 0.2f);
    // a fence behind it
    for (int i = -12; i <= 12; ++i) s->add(DAI_MESH_BOX, { 0.5f * (float)i, 0, -4 }, { 0.12f, 3, 0.05f }, { 1, 1, 1 }, 0, 0.1f);
    const auto stand = [&](float x) { s->things[0].position.x = x; look_aside(s, x); };
    stand(0);
    const Row sharp = middle_of(s->draw(1));
    stand(-0.4f);
    const Row run = middle_of(draw_moving(s, 1, [&] { stand(0); }));
    CHECK(run.wide(0.5) == sharp.wide(0.5), "the runner is %d pixels wide, at rest %d", run.wide(0.5), sharp.wide(0.5));
    const auto ripple = [](const Row &row) {
        const auto side = std::minmax_element(row.light.begin() + 4, row.light.begin() + 40);
        return *side.second - *side.first;
    };
    CHECK(ripple(run) < ripple(sharp) * 0.5, "the fence behind stands out by %.3f, at rest by %.3f", ripple(run), ripple(sharp));
}

// A lamp crosses the picture while eight frames are taken, once with and once without smear.
double ripple_of_flight(Stage *s, float share) {
    const uint32_t FRAMES = 8;
    std::vector<dai_render_instance> earlier;
    const auto fly = [&](uint32_t frame) {
        earlier = s->things;
        s->things[0].position.x = ((float)frame + 0.5f) / (float)FRAMES * 1.6f - 0.8f;
        dai_render_motion(s->r, earlier.data(), (uint32_t)earlier.size(), share);
    };
    s->things[0].position.x = -0.8f - 0.1f;     // one step before the first
    s->draw(1);
    const Row row = middle_of(s->draw(FRAMES, fly));
    const auto inner = std::minmax_element(row.light.begin() + WIDTH / 2 - 16, row.light.begin() + WIDTH / 2 + 16);
    return (*inner.second - *inner.first) / *inner.second;
}

void check_gathered(Stage *s) {
    std::printf("[4] gathered\n");
    set_post(s);
    look_aside(s, 0);
    const double steps = ripple_of_flight(s, 0), smooth = ripple_of_flight(s, 1);
    CHECK(steps > 0.95, "without smear the gaps between two moments are only %.2f deep", steps);
    CHECK(smooth < 0.5, "%.2f deep with it", smooth);
}

// A post that hangs on one joint.
uint32_t bending_mesh(dai_renderer *r) {
    std::vector<dai_vertex> v;
    std::vector<uint32_t> index;
    const float half = 0.05f;
    for (const float y : { -1.0f, 1.0f })
        for (const float x : { -half, half }) {
            dai_vertex p{};
            p.position = { x, y, 0 };
            p.normal = { 0, 0, 1 };
            p.weights[0] = 1;
            v.push_back(p);
        }
    index = { 0, 1, 2, 2, 1, 3 };
    return dai_render_mesh_create(r, v.data(), (uint32_t)v.size(), index.data(), (uint32_t)index.size());
}

void check_figure(Stage *s) {
    std::printf("[5] a figure\n");
    s->things.clear();
    dai_render_instance &figure = s->add(bending_mesh(s->r), { 0, 0, 0 }, { 1, 1, 1 }, { 1, 1, 1 }, 0, 0.8f);
    figure.joint_count = 1;
    look_aside(s, 0);
    float joints[32] = {};
    for (int m = 0; m < 2; ++m)
        for (int i = 0; i < 4; ++i) joints[m * 16 + i * 5] = 1;
    joints[16 + 12] = -WAY;                     // the second is where the first was
    dai_render_joints(s->r, joints, 2);
    const Row sharp = middle_of(s->draw(1));
    const Row smeared = middle_of(draw_moving(s, 1, [] {}));
    CHECK(smeared.wide() == sharp.wide(), "smeared in the same pose");
    std::vector<dai_render_instance> earlier = s->things;
    earlier[0].joint_offset = 1;
    dai_render_motion(s->r, earlier.data(), 1, 1);
    const Row bent = middle_of(s->draw(1));
    const double longer = bent.wide() - sharp.wide(), expected = WAY * pixels_per_metre();
    CHECK(std::fabs(longer - expected) < 3, "%.0f pixels longer for a way of %.1f", longer, expected);
}

void check_cut(Stage *s) {
    std::printf("[6] a cut\n");
    set_post(s);
    look_aside(s, 0);
    const Picture sharp = s->draw(1);
    s->look({ 5, 0, 3 }, { 0, 0, 0 }, FOV);
    const Picture after = draw_moving(s, 1, [&] { look_aside(s, 0); });
    CHECK(greatest_difference(sharp, after) <= 1, "the way from the last camera is smeared");
}

} // namespace

int main() {
    Stage s;
    if (!s.open()) return 1;
    s.effects("");
    check_camera(&s);
    check_things(&s);
    check_followed(&s);
    check_gathered(&s);
    check_figure(&s);
    check_cut(&s);
    dai_render_destroy(s.r);
    return finish("motion");
}
