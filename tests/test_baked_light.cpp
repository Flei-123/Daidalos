// Daidalos - showing baked light (include/dai_baked_light.h).
//
//   DAI_SHADER_DIR=shaders ./build/test_baked_light
//
//   [1] a light map lights its object by the value in it, texel by texel
//   [2] what has no light map is lit by the probes, from the side they say
//   [3] outside the probes the plain ambient light is back
//   [4] a lamp that is in the map does not light the mapped surface twice
//   [5] taking the light off gives the first picture again, to the byte
//   [6] a mesh read back is the mesh that went in
//   [7] a lamp group adds its layer as bright as it is told to

#include "dai_baked_light.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int g_fail = 0, g_pass = 0;

#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL %s:%d  ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDTH = 128, HEIGHT = 72;
const uint32_t PAGE = 4;

typedef std::vector<uint8_t> Picture;   // RGBA

// Shared exponent 2^0: a colour channel of `v` is the mantissa v * 512.
uint32_t rgb9e5(float v) { return (uint32_t)(v * 256.0f) * (1u | 1u << 9 | 1u << 18) | 16u << 27; }

// A board standing in the picture, 2 m wide and high, facing the camera.
dai_mesh make_board(dai_renderer *r) {
    dai_vertex v[4] = {};
    const float corner[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
    for (int i = 0; i < 4; ++i) {
        v[i].position = dai_vec3{ corner[i][0], corner[i][1], 0 };
        v[i].normal = dai_vec3{ 0, 0, 1 };
        dai_vertex_set_light_uv(&v[i], corner[i][0] * 0.5f + 0.5f, corner[i][1] * 0.5f + 0.5f);
    }
    const uint32_t idx[6] = { 0, 1, 2, 0, 2, 3 };
    return dai_render_mesh_create(r, v, 4, idx, 6);
}

struct Stage {
    dai_renderer *r = nullptr;
    dai_mesh board = 0;
    std::vector<uint32_t> irradiance = std::vector<uint32_t>(PAGE * PAGE);
    std::vector<uint8_t> direction = std::vector<uint8_t>(PAGE * PAGE * 4, 128);     // from everywhere
    std::vector<float> probes;
    dai_light_rect rect = { { 1, 1 }, { 0, 0 }, 0, {} };

    bool open() {
        dai_render_desc desc = {};
        desc.width = WIDTH;
        desc.height = HEIGHT;
        desc.validation = std::getenv("DAI_VALIDATION") ? 1 : 0;
        char err[256] = { 0 };
        r = dai_render_create(&desc, err, sizeof(err));
        if (!r) { std::printf("renderer: %s\n", err); return false; }
        dai_render_camera(r, dai_vec3{ 0, 0, 3 }, dai_vec3{ 0, 0, 0 }, dai_vec3{ 0, 1, 0 }, 50, 0.1f, 50);
        dai_render_sun(r, dai_vec3{ 0, 1, 0 }, dai_vec3{ 1, 1, 1 }, 0);
        dai_render_ambient(r, dai_vec3{ 1, 1, 1 }, dai_vec3{ 1, 1, 1 }, 0.1f);
        dai_render_fog(r, 0, dai_vec3{ 0, 0, 0 });
        dai_render_exposure(r, 1);
        board = make_board(r);
        return true;
    }

    // Bright on the left half, dark on the right.
    dai_baked_light light() {
        for (uint32_t i = 0; i < PAGE * PAGE; ++i) irradiance[i] = rgb9e5(i % PAGE < PAGE / 2 ? 0.8f : 0.1f);
        dai_baked_light b = {};
        b.page_size = PAGE;
        b.pages = 1;
        b.irradiance = irradiance.data();
        b.direction = direction.data();
        b.rects = &rect;
        b.rect_count = 1;
        return b;
    }

    // Light from -x only, in a box of 2 x 2 x 2 probes 4 m apart.
    void add_probes(dai_baked_light *b, dai_vec3 origin) {
        probes.assign(8 * 12, 0.0f);
        for (size_t i = 0; i < probes.size(); i += 4) { probes[i] = -0.25f; probes[i + 3] = 0.25f; }
        for (uint32_t &n : b->probe_count) n = 2;
        b->probe_origin = origin;
        b->probe_spacing = 4;
        b->probes = probes.data();
    }

    Picture draw(uint32_t light_map, float turn = 0) {
        dai_render_instance board_at = dai_render_instance_default();
        board_at.mesh = board;
        board_at.light_map = light_map;
        board_at.color = dai_vec3{ 0.8f, 0.8f, 0.8f };
        board_at.rotation = dai_quat{ 0, std::sin(turn / 2), 0, std::cos(turn / 2) };
        CHECK(dai_render_frame(r, &board_at, 1) == DAI_OK, "frame: %s", dai_render_last_error(r));
        Picture p((size_t)WIDTH * HEIGHT * 4);
        dai_render_readback(r, p.data(), p.size());
        return p;
    }
};

// Mean brightness of a patch `x` metres off the middle of the board.
float patch(const Picture &p, float x) {
    const int middle = (int)WIDTH / 2 + (int)(x * 25);
    float sum = 0;
    for (int py = (int)HEIGHT / 2 - 3; py < (int)HEIGHT / 2 + 3; ++py)
        for (int px = middle - 3; px < middle + 3; ++px) sum += p[((size_t)py * WIDTH + px) * 4 + 1];
    return sum / 36;
}

void test_map(Stage &s) {
    const Picture before = s.draw(0);
    dai_baked_light b = s.light();
    CHECK(dai_render_baked_light(s.r, &b) == DAI_OK, "upload: %s", dai_render_last_error(s.r));
    const Picture lit = s.draw(1);
    const float left = patch(lit, -0.7f), right = patch(lit, 0.7f), plain = patch(before, 0);
    CHECK(left > plain * 2 && std::fabs(right - plain) < plain * 0.25f,
          "map 0.8 | 0.1 against ambient 0.1: %.0f | %.0f against %.0f", left, right, plain);

    // a map says 0.1, the lamp in front of it has to be left out
    dai_light lamp = dai_light_point(dai_vec3{ 0.7f, 0, 1.5f }, dai_vec3{ 1, 1, 1 }, 4, 6);
    lamp.baked = 1;
    dai_render_lights(s.r, &lamp, 1);
    const float in_map = patch(s.draw(1), 0.7f), live = patch(s.draw(0), 0.7f);
    CHECK(live > in_map * 1.5f, "a baked lamp lights the mapped board again: %.0f, unmapped %.0f", in_map, live);
    dai_render_lights(s.r, nullptr, 0);

    dai_render_baked_light(s.r, nullptr);
    CHECK(s.draw(0) == before, "the picture did not come back");
}

void test_probes(Stage &s) {
    const float plain = patch(s.draw(0), 0);
    dai_baked_light b = {};
    s.add_probes(&b, dai_vec3{ -2, -2, -2 });
    CHECK(dai_render_baked_light(s.r, &b) == DAI_OK, "probes only: %s", dai_render_last_error(s.r));
    const float towards = patch(s.draw(0, -1.0f), 0), away = patch(s.draw(0, 1.0f), 0);
    CHECK(towards > away * 1.5f, "light from the left: turned to it %.0f, away %.0f", towards, away);

    s.add_probes(&b, dai_vec3{ 40, -2, -2 });
    dai_render_baked_light(s.r, &b);
    const float outside = patch(s.draw(0), 0);
    CHECK(std::fabs(outside - plain) <= 1, "far from the probes: %.0f, plain ambient %.0f", outside, plain);
    dai_render_baked_light(s.r, nullptr);
}

void test_groups(Stage &s) {
    dai_baked_light b = s.light();
    std::vector<uint32_t> dim(PAGE * PAGE, rgb9e5(0.6f));
    b.group_count = 1;
    b.group_irradiance = dim.data();
    CHECK(dai_render_baked_light(s.r, &b) == DAI_OK, "upload: %s", dai_render_last_error(s.r));
    const float full = patch(s.draw(1), 0.7f);
    const float off[1] = { 0.0f };
    dai_render_light_groups(s.r, off, 1);
    const float dark = patch(s.draw(1), 0.7f);
    CHECK(full > dark * 1.8f, "the group's layer: burning %.0f, out %.0f", full, dark);
    const float on[1] = { 1.0f };
    dai_render_light_groups(s.r, on, 1);
    CHECK(std::fabs(patch(s.draw(1), 0.7f) - full) <= 1, "and back on");
    dai_render_baked_light(s.r, nullptr);
}

void test_read_back(Stage &s) {
    uint32_t vcount = 0, icount = 0;
    CHECK(dai_render_mesh_read(s.r, s.board, 0, nullptr, &vcount, nullptr, &icount, nullptr) && vcount == 4 && icount == 6,
          "counts %u %u", vcount, icount);
    std::vector<dai_vertex> v(vcount);
    std::vector<uint32_t> idx(icount);
    dai_render_mesh_read(s.r, s.board, 0, v.data(), nullptr, idx.data(), nullptr, nullptr);
    CHECK(v[2].position.x == 1 && v[2].weights[0] == 1 && idx[5] == 3, "the mesh came back different");
    CHECK(!dai_render_mesh_read(s.r, s.board, 1, nullptr, &vcount, nullptr, nullptr, nullptr), "a level it never had");
}

} // namespace

int main() {
    Stage stage;
    if (!stage.open()) return 1;
    test_map(stage);
    test_probes(stage);
    test_groups(stage);
    test_read_back(stage);
    dai_render_destroy(stage.r);
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
