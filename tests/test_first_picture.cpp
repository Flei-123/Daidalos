// The first picture of a scene: its shaders are made ahead and at once, its textures go up
// together, the pictures of smoke and flames are kept - and none of that can be seen.
#include "stage.hpp"

#include "dai_particles.h"
#include "particles/kept_pictures.hpp"
#include "rhi_vulkan_pipeline.hpp"

#include <algorithm>
#include <filesystem>

using namespace stage;

namespace {

const char CACHE[] = "build/first_picture_cache";

void use_cache() {
    std::error_code ignored;
    std::filesystem::remove_all(CACHE, ignored);
#ifdef _WIN32
    _putenv_s("DAI_TEXTURE_CACHE", CACHE);
#else
    setenv("DAI_TEXTURE_CACHE", CACHE, 1);
#endif
}

dai_texture plain_texture(dai_renderer *r, uint8_t red, uint8_t green, uint32_t size) {
    std::vector<uint8_t> px((size_t)size * size * 4, 255);
    for (size_t i = 0; i < px.size(); i += 4) { px[i] = red; px[i + 1] = green; px[i + 2] = 0; }
    return dai_render_texture_create(r, px.data(), size, size, DAI_TEXTURE_COLOR_MAP);
}

dai_material glass(dai_renderer *r) {
    dai_material_desc d = dai_material_desc_default();
    d.transparency = 0.8f;
    d.roughness = 0.1f;
    return dai_render_material_create(r, &d);
}

// Something for most kinds of shader: a texture, glass, smoke, a shadow, the sky.
bool set_up(Stage *s, const char *effects) {
    if (!s->open()) return false;
    s->effects(effects);
    dai_render_sun(s->r, { 0.4f, 0.8f, 0.4f }, { 1, 1, 1 }, 2);
    dai_render_sky(s->r, 1);
    s->look({ 0, 1, 6 }, { 0, 0, 0 });
    s->add(DAI_MESH_BOX, { 0, -1.2f, 0 }, { 5, 0.1f, 5 }, { 1, 1, 1 }, s->material(0.8f, 0, 0, plain_texture(s->r, 200, 60, 256)));
    s->add(DAI_MESH_SPHERE, { -1, 0, 0 }, { 0.7f, 0.7f, 0.7f }, { 1, 1, 1 }, s->material(0.3f, 1));
    s->add(DAI_MESH_BOX, { 0.6f, 0, 1 }, { 0.6f, 0.8f, 0.02f }, { 0.6f, 0.9f, 1 }, glass(s->r));
    dai_particle p = {};
    p.position = { 1.5f, 0, -1 };
    p.size = 1.5f;
    p.color = { 0.8f, 0.8f, 0.8f };
    p.alpha = 1;
    p.blend = DAI_BLEND_SMOKE;
    p.age = 0.3f;
    dai_render_particles(s->r, &p, 1);
    return true;
}

void make_ready(Stage &s) {
    dai_render_lights(s.r, s.lamps.data(), (uint32_t)s.lamps.size());
    dai_render_make_ready(s.r, s.things.data(), (uint32_t)s.things.size());
}

uint32_t shaders_still_missing(Stage &s) {
    s.r->pipelines_noted = true;
    s.draw(1);
    s.r->pipelines_noted = false;
    const uint32_t missing = (uint32_t)s.r->wanted_pipelines.size();
    s.r->wanted_pipelines.clear();
    return missing;
}

void check_same_picture(const char *effects) {
    Stage usual, ready;
    if (!set_up(&usual, effects) || !set_up(&ready, effects)) return;
    CHECK(shaders_still_missing(ready) > 0, "%s: nothing was missing before, so this proves nothing", effects);
    make_ready(ready);
    CHECK(shaders_still_missing(ready) == 0, "%s: the first picture still waits for shaders", effects);
    const Picture a = usual.still(), b = ready.still();
    const double most = greatest_difference(a, b);
    CHECK(most <= 2, "%s: the picture became another one, by up to %.0f", effects, most);
    dai_render_destroy(usual.r);
    dai_render_destroy(ready.r);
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
    check_same_picture("");
    check_same_picture("antialias=taa bloom=on");
    check_same_picture("bounce=high");
    check_uploads_together();
    std::error_code ignored;
    std::filesystem::remove_all(CACHE, ignored);
    return finish("test_first_picture");
}
