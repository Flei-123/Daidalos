// Detail maps, the hidden repeat and picture files on a real Vulkan device.
//
//   DAI_SHADER_DIR=shaders ./build/test_surface_detail

#include "dai_render.h"
#include "gputex/compress.hpp"
#include "gputex/ktx2.hpp"
#include "gputex/mips.hpp"

#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDTH = 256, HEIGHT = 256;
const uint32_t REPEATS = 8;                // of the maps across the picture
using Pixels = std::vector<uint8_t>;

// Straight at a wall that fills the picture.
Pixels wall(dai_renderer *r, const dai_material_desc &desc) {
    dai_render_instance in = dai_render_instance_default();
    in.mesh = DAI_MESH_BOX;
    in.scale = dai_vec3{ 4, 4, 0.5f };
    in.material = dai_render_material_create(r, &desc);
    dai_render_frame(r, &in, 1);
    Pixels px((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, px.data(), px.size());
    dai_render_material_destroy(r, in.material);
    return px;
}

double difference(const Pixels &a, const Pixels &b) {
    double sum = 0;
    for (size_t i = 0; i < a.size(); ++i) sum += std::abs((int)a[i] - (int)b[i]);
    return sum / (double)a.size();
}

// How much the picture changes when it is moved by one repeat of the maps.
double off_repeat(const Pixels &px) {
    const uint32_t step = WIDTH / REPEATS;
    double sum = 0;
    for (uint32_t y = 0; y < HEIGHT; ++y)
        for (uint32_t x = 0; x + step < WIDTH; ++x)
            sum += std::abs((int)px[(y * WIDTH + x) * 4] - (int)px[(y * WIDTH + x + step) * 4]);
    return sum / (double)(HEIGHT * (WIDTH - step));
}

double mean(const Pixels &px) {
    double sum = 0;
    for (size_t i = 0; i < px.size(); i += 4) sum += px[i + 1];
    return sum / (double)(px.size() / 4);
}

dai_material_desc plain_wall() {
    dai_material_desc desc = dai_material_desc_default();
    desc.base_color = dai_vec3{ 0.5f, 0.5f, 0.5f };
    desc.flags = DAI_MAT_TRIPLANAR;
    desc.triplanar_scale = 1;
    return desc;
}

// Soft blobs, the same at both edges.
Pixels blobs(uint32_t size) {
    Pixels px((size_t)size * size * 4, 255);
    for (uint32_t y = 0; y < size; ++y)
        for (uint32_t x = 0; x < size; ++x) {
            const bool on = ((x * 4 / size) * 7 + (y * 4 / size) * 5 + (x * 4 / size) * (y * 4 / size)) % 3 == 0;
            for (int c = 0; c < 3; ++c) px[(y * size + x) * 4 + c] = on ? 230 : 40;
        }
    return px;
}

dai_texture detail_of(dai_renderer *r, uint8_t x, uint8_t y, uint8_t brightness) {
    const uint8_t px[4] = { x, y, brightness, 255 };
    return dai_render_texture_create(r, px, 1, 1, DAI_TEXTURE_DATA_MAP);
}

void test_detail(dai_renderer *r) {
    dai_material_desc desc = plain_wall();
    const Pixels bare = wall(r, desc);
    desc.detail_tex = detail_of(r, 128, 128, 128);
    CHECK(difference(wall(r, desc), bare) < 1.0, "a neutral detail map changes the wall");
    desc.detail_tex = detail_of(r, 128, 128, 64);
    const Pixels dark = wall(r, desc);
    CHECK(mean(dark) < mean(bare) - 10, "brightness: %.1f against %.1f", mean(dark), mean(bare));
    desc.detail_strength = 0;
    CHECK(wall(r, desc) == bare, "a detail map of strength 0 is still there");
    desc.detail_strength = 1;
    desc.detail_tex = detail_of(r, 200, 128, 128);         // towards +x, where the light is
    const double towards = mean(wall(r, desc));
    desc.detail_tex = detail_of(r, 56, 128, 128);
    const double away = mean(wall(r, desc));
    CHECK(towards > away + 10, "a lean of the detail does nothing: %.1f against %.1f", towards, away);
    desc.flags = 0;                                        // and through the UV set
    desc.detail_tex = detail_of(r, 128, 128, 64);
    CHECK(mean(wall(r, desc)) < mean(bare) - 10, "no detail through the UV set");
}

void test_hidden_repeat(dai_renderer *r) {
    dai_material_desc desc = plain_wall();
    desc.base_color_tex = dai_render_texture_create(r, blobs(64).data(), 64, 64, DAI_TEXTURE_COLOR_MAP);
    const Pixels repeating = wall(r, desc);
    desc.flags |= DAI_MAT_ANTI_TILE;
    const Pixels hidden = wall(r, desc);
    std::printf("  moved by one repeat: %.1f of 255 with it, %.1f without\n", off_repeat(hidden), off_repeat(repeating));
    CHECK(off_repeat(repeating) < 4, "the plain wall does not repeat: %.1f", off_repeat(repeating));
    CHECK(off_repeat(hidden) > off_repeat(repeating) + 15, "the repeat still shows: %.1f", off_repeat(hidden));
    CHECK(std::abs(mean(hidden) - mean(repeating)) < 12, "it changes the brightness of the wall");
}

// A sign on a wall reads as it was drawn: its top is up and its left is left.
void test_pictures_hang_upright(dai_renderer *r) {
    const uint8_t corner[16] = { 255, 255, 255, 255, 0, 0, 0, 255, 0, 0, 0, 255, 0, 0, 0, 255 };     // white top left
    dai_material_desc desc = plain_wall();
    desc.base_color_tex = dai_render_texture_create(r, corner, 2, 2, DAI_TEXTURE_PICTURE);
    const Pixels px = wall(r, desc);
    const uint32_t metre = WIDTH / REPEATS, middle = WIDTH / 2;          // one picture: right of and below the middle
    auto at = [&](uint32_t quarter_x, uint32_t quarter_y) {
        return (int)px[((size_t)(middle + quarter_y * metre / 4) * WIDTH + middle + quarter_x * metre / 4) * 4];
    };
    CHECK(at(1, 1) > at(3, 1) + 60 && at(1, 1) > at(1, 3) + 60 && at(1, 1) > at(3, 3) + 60,
          "top left %d, top right %d, bottom left %d, bottom right %d", at(1, 1), at(3, 1), at(1, 3), at(3, 3));
}

dai_texture load(dai_renderer *r, const gputex::TextureData &t) {
    const std::vector<uint8_t> file = gputex::write_ktx2(t);
    return dai_render_texture_load_memory(r, file.data(), file.size(), DAI_TEXTURE_COLOR_MAP);
}

// A KTX2 is a map like any other, in blocks or not, with its mips or without.
void test_ktx2_maps(dai_renderer *r) {
    const uint32_t size = 128;
    const Pixels px = blobs(size);
    const gputex::TextureData plain = gputex::build_mips(px.data(), size, size, gputex::Content::COLOUR);
    const gputex::TextureData blocks = gputex::compress(plain, gputex::Format::BC7);
    gputex::TextureData alone = blocks;
    alone.levels.resize(1);
    dai_material_desc desc = plain_wall();
    desc.base_color_tex = dai_render_texture_create(r, px.data(), size, size, DAI_TEXTURE_COLOR_MAP);
    const Pixels wanted = wall(r, desc);
    for (int compression = 0; compression < 2; ++compression) {
        dai_render_texture_compression(r, compression);
        for (const gputex::TextureData *t : std::vector<const gputex::TextureData *>{ &plain, &blocks, &alone }) {
            const uint64_t before = dai_render_texture_bytes(r);
            desc.base_color_tex = load(r, *t);
            CHECK(desc.base_color_tex != 0, "not loaded: %s", dai_render_last_error(r));
            CHECK(difference(wall(r, desc), wanted) < 1.5, "another picture, %.2f off", difference(wall(r, desc), wanted));
            if (!compression)
                CHECK(dai_render_texture_bytes(r) - before >= size * size * 4, "in blocks although that is switched off");
        }
    }
    std::vector<uint8_t> broken = gputex::write_ktx2(blocks);
    broken.resize(broken.size() / 2);
    CHECK(!dai_render_texture_load_memory(r, broken.data(), broken.size(), DAI_TEXTURE_COLOR_MAP) &&
          dai_render_last_error(r)[0], "half a file is a texture");
}

}  // namespace

int main() {
    dai_render_desc desc{};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("no renderer: %s\n", err); return 77; }
    // 8 m of the wall across the picture, one repeat per metre.
    dai_render_camera(r, dai_vec3{ 0, 0, 40.5f }, dai_vec3{ 0, 0, 0 }, dai_vec3{ 0, 1, 0 }, 11.42f, 1, 100);
    dai_render_light(r, dai_vec3{ 0.6f, 0.2f, 0.7f });
    test_detail(r);
    test_hidden_repeat(r);
    test_pictures_hang_upright(r);
    test_ktx2_maps(r);
    dai_render_destroy(r);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
