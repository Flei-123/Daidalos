// Compressed surface maps on a real Vulkan device: they take a quarter of the
// memory, look the same, are kept on disk - and are left out where the GPU or
// the host does not want them.
//
//   DAI_SHADER_DIR=shaders ./build/test_texture_memory

#include "dai_render.h"
#include "daitex/bake.hpp"
#include "daitex/library.hpp"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <vector>

namespace {

int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...) do { \
    if (cond) { ++g_pass; } \
    else { ++g_fail; std::printf("  FAIL "); std::printf(__VA_ARGS__); std::printf("\n"); } \
} while (0)

const uint32_t WIDTH = 256, HEIGHT = 256, SIZE = 512;
const char *const CACHE = "build/texture_memory_cache";

int cached_files() {
    std::error_code none;
    int count = 0;
    for (std::filesystem::directory_iterator it(CACHE, none), end; !none && it != end; it.increment(none)) ++count;
    return count;
}

struct Shot {
    std::vector<uint8_t> px;
    uint64_t bytes = 0;
};

// A ball in this surface, and what its textures cost.
Shot photograph(dai_renderer *r, const daitex::Bake &maps) {
    Shot shot;
    const uint64_t before = dai_render_texture_bytes(r);
    dai_material_desc desc = dai_material_desc_default();
    desc.base_color_tex = dai_render_texture_create(r, maps.base_color.data(), maps.size, maps.size, DAI_TEXTURE_COLOR_MAP);
    desc.orm_tex = dai_render_texture_create(r, maps.orm.data(), maps.size, maps.size, DAI_TEXTURE_DATA_MAP);
    desc.normal_tex = dai_render_texture_create(r, maps.normal.data(), maps.size, maps.size, DAI_TEXTURE_NORMAL_MAP);
    desc.metallic = 1;
    desc.flags = DAI_MAT_TRIPLANAR;
    shot.bytes = dai_render_texture_bytes(r) - before;

    dai_render_instance ball = dai_render_instance_default();
    ball.mesh = DAI_MESH_SPHERE;
    ball.scale = dai_vec3{ 1, 1, 1 };
    ball.material = dai_render_material_create(r, &desc);
    dai_render_frame(r, &ball, 1);
    shot.px.resize((size_t)WIDTH * HEIGHT * 4);
    dai_render_readback(r, shot.px.data(), shot.px.size());

    dai_render_material_destroy(r, ball.material);
    for (dai_texture t : { desc.base_color_tex, desc.orm_tex, desc.normal_tex }) dai_render_texture_destroy(r, t);
    CHECK(dai_render_texture_bytes(r) == before, "destroyed textures still count");
    return shot;
}

double mean_difference(const Shot &a, const Shot &b) {
    double sum = 0;
    for (size_t i = 0; i < a.px.size(); ++i) sum += std::abs((int)a.px[i] - (int)b.px[i]);
    return sum / (double)a.px.size();
}

void test_surface_maps(dai_renderer *r, const daitex::Bake &maps) {
    const int able = dai_render_texture_compression(r, 1);
    const Shot packed = photograph(r, maps);
    const int files = cached_files();
    const Shot again = photograph(r, maps);
    CHECK(dai_render_texture_compression(r, 0) == 0, "compression cannot be switched off");
    const Shot plain = photograph(r, maps);
    dai_render_texture_compression(r, 1);
    std::printf("  three %u px maps: %.2f MB plain, %.2f MB on this device, pictures differ by %.2f of 255\n", SIZE,
                plain.bytes / 1048576.0, packed.bytes / 1048576.0, mean_difference(packed, plain));
    CHECK(plain.bytes >= 3ull * SIZE * SIZE * 4, "the plain maps are too small: %llu", (unsigned long long)plain.bytes);
    CHECK(mean_difference(packed, plain) < 1.0, "compression shows");
    CHECK(again.px == packed.px && cached_files() == files, "the second load did not come from the cache");
    if (!able) {
        std::printf("  this device has no BC formats: RGBA8 it is\n");
        CHECK(packed.bytes == plain.bytes && files == 0, "compressed for a device that cannot read it");
        return;
    }
    CHECK(files == 3, "%d files in the cache", files);
    CHECK(packed.bytes * 10 < plain.bytes * 3, "%llu of %llu bytes", (unsigned long long)packed.bytes,
          (unsigned long long)plain.bytes);
}

void test_exact_pictures_are_left_alone(dai_renderer *r, const daitex::Bake &maps) {
    const uint64_t before = dai_render_texture_bytes(r);
    dai_render_texture_create(r, maps.base_color.data(), SIZE, SIZE, DAI_TEXTURE_PICTURE);
    CHECK(dai_render_texture_bytes(r) - before >= (uint64_t)SIZE * SIZE * 4, "a UI picture was compressed");
}

}  // namespace

int main() {
    std::error_code none;
    std::filesystem::remove_all(CACHE, none);
#ifdef _WIN32
    _putenv_s("DAI_TEXTURE_CACHE", CACHE);
#else
    setenv("DAI_TEXTURE_CACHE", CACHE, 1);
#endif
    dai_render_desc desc{};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("no renderer: %s\n", err); return 77; }
    dai_render_camera(r, dai_vec3{ 0, 0.6f, 3 }, dai_vec3{ 0, 0, 0 }, dai_vec3{ 0, 1, 0 }, 45, 0.1f, 50);
    dai_render_light(r, dai_vec3{ 0.4f, 0.7f, 0.6f });

    daitex::Graph graph;
    std::string why;
    daitex::Bake maps;
    CHECK(daitex::load_reference("dragon_scales", "", &graph, &why), "%s", why.c_str());
    graph.resolution = SIZE;
    CHECK(daitex::bake(graph, &maps), "nothing baked");
    test_surface_maps(r, maps);
    test_exact_pictures_are_left_alone(r, maps);
    dai_render_destroy(r);
    std::filesystem::remove_all(CACHE, none);
    std::printf("\n%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
