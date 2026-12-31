// The first picture of a scene: its textures go up together, the pictures of smoke and
// flames are kept - and none of that can be seen.
#include "env.hpp"
#include "stage.hpp"

#include "particles/kept_pictures.hpp"

#include <algorithm>
#include <filesystem>

using namespace stage;

namespace {

const char CACHE[] = "build/first_picture_cache";

void use_cache() {
    std::error_code ignored;
    std::filesystem::remove_all(CACHE, ignored);
    set_env("DAI_TEXTURE_CACHE", CACHE);
}

dai_texture plain_texture(dai_renderer *r, uint8_t red, uint8_t green, uint32_t size) {
    std::vector<uint8_t> px((size_t)size * size * 4, 255);
    for (size_t i = 0; i < px.size(); i += 4) { px[i] = red; px[i + 1] = green; px[i + 2] = 0; }
    return dai_render_texture_create(r, px.data(), size, size, DAI_TEXTURE_COLOR_MAP);
}

// Far more than one block of staging memory, one gone before anything was drawn.
void check_uploads_together() {
    Stage s;
    if (!s.open()) return;
    s.effects("");
    dai_render_ambient(s.r, { 1, 1, 1 }, { 1, 1, 1 }, 1);
    s.look({ 0, 0, 5 }, { 0, 0, 0 });
    dai_render_texture_destroy(s.r, plain_texture(s.r, 0, 255, 512));
    const int ACROSS = 6;
    for (int i = 0; i < ACROSS; ++i)
        s.add(DAI_MESH_BOX, { -1.5f + 0.6f * i, 0, 0 }, { 0.28f, 0.5f, 0.1f }, { 1, 1, 1 },
              s.material(1, 0, 0, plain_texture(s.r, i % 2 ? 255 : 0, i % 2 ? 0 : 255, 2048)));
    const Picture p = s.draw(1);
    for (int i = 0; i < ACROSS; ++i) {
        const float half_height = 5 * std::tan(20 * 3.14159265f / 180), x = (-1.5f + 0.6f * i) / half_height;
        const Rgb c = p.at((uint32_t)(WIDTH / 2 + x * HEIGHT / 2), HEIGHT / 2);
        CHECK(i % 2 ? c.r > 3 * c.g : c.g > 3 * c.r, "box %d wears %f %f %f", i, c.r, c.g, c.b);
    }
    dai_render_destroy(s.r);
}

void check_kept_pictures() {
    const daiparticles::PuffPictures made = daiparticles::kept_puff_pictures(), kept = daiparticles::kept_puff_pictures();
    const auto files = std::filesystem::directory_iterator(CACHE);
    CHECK(std::count_if(begin(files), end(files), [](const auto &) { return true; }) == 2, "the puffs are not in the cache");
    CHECK(made.near_sides.width == kept.near_sides.width && made.near_sides.rgba == kept.near_sides.rgba &&
          made.far_sides.rgba == kept.far_sides.rgba, "the kept puffs are other ones");
}

} // namespace

int main() {
    use_cache();
    check_kept_pictures();
    check_uploads_together();
    std::error_code ignored;
    std::filesystem::remove_all(CACHE, ignored);
    return finish("test_first_picture");
}
