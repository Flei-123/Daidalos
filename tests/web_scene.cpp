// One small scene, drawn natively and in the browser; tools/web/check_scene.py compares
// the two pictures. Mesh, textured material, sun and lamp shadows, sky, post chain.
//
//   web_scene <out.ppm>

#include "dai_render.h"

#include <cstdio>
#include <vector>

namespace {

const uint32_t WIDTH = 640, HEIGHT = 360;
const int CHECKS = 8, CHECK_PIXELS = 16;

dai_material checker_material(dai_renderer *r) {
    const uint32_t edge = CHECKS * CHECK_PIXELS;
    std::vector<uint8_t> pixels((size_t)edge * edge * 4, 255);
    for (uint32_t y = 0; y < edge; ++y)
        for (uint32_t x = 0; x < edge; ++x) {
            const bool light = ((x / CHECK_PIXELS) + (y / CHECK_PIXELS)) % 2 == 0;
            uint8_t *p = &pixels[((size_t)y * edge + x) * 4];
            p[0] = light ? 220 : 60; p[1] = light ? 200 : 90; p[2] = light ? 160 : 120;
        }
    dai_material_desc m = dai_material_desc_default();
    m.base_color_tex = dai_render_texture_create(r, pixels.data(), edge, edge, DAI_TEXTURE_COLOR_MAP);
    m.roughness = 0.7f;
    return dai_render_material_create(r, &m);
}

dai_render_instance thing(uint32_t mesh, dai_vec3 at, dai_vec3 scale, dai_vec3 color, float roughness = 0.6f) {
    dai_render_instance i = {};
    i.position = at;
    i.rotation = { 0, 0, 0, 1 };
    i.scale = scale;
    i.color = color;
    i.mesh = mesh;
    i.roughness = roughness;
    return i;
}

void light_scene(dai_renderer *r) {
    dai_render_camera(r, { 6, 4.5f, 9 }, { 0, 1, 0 }, { 0, 1, 0 }, 45, 0.1f, 200);
    dai_render_sun(r, { 0.5f, 0.8f, 0.3f }, { 1.0f, 0.95f, 0.85f }, 3.0f);
    dai_render_ambient(r, { 0.35f, 0.45f, 0.65f }, { 0.25f, 0.2f, 0.15f }, 0.8f);
    dai_render_sky(r, 1);
    dai_light lamp = {};
    lamp.position = { -2.5f, 2.0f, 2.0f };
    lamp.range = 8.0f;
    lamp.color = { 1.0f, 0.4f, 0.1f };
    lamp.intensity = 30.0f;
    dai_render_lights(r, &lamp, 1);
}

std::vector<dai_render_instance> things(dai_renderer *r) {
    std::vector<dai_render_instance> out;
    out.push_back(thing(DAI_MESH_BOX, { 0, -0.5f, 0 }, { 9, 0.5f, 9 }, { 1, 1, 1 }));
    out.back().material = checker_material(r);
    // large fields: the software renderer the native picture comes from has no anisotropic filter
    out.back().uv_scale = { 1, 1 };
    out.push_back(thing(DAI_MESH_BOX, { -2, 0.75f, -0.5f }, { 0.75f, 0.75f, 0.75f }, { 0.7f, 0.1f, 0.08f }));
    out.push_back(thing(DAI_MESH_SPHERE, { 0.3f, 1.0f, 0.5f }, { 1, 1, 1 }, { 0.1f, 0.35f, 0.7f }, 0.15f));
    out.push_back(thing(DAI_MESH_CYLINDER, { 2.5f, 1.0f, -1.0f }, { 0.6f, 1.0f, 0.6f }, { 0.15f, 0.55f, 0.2f }));
    out.push_back(thing(DAI_MESH_CONE, { 1.8f, 0.6f, 2.0f }, { 0.5f, 0.6f, 0.5f }, { 0.85f, 0.65f, 0.1f }));
    return out;
}

} // namespace

int main(int argc, char **argv) {
    dai_render_desc desc = {};
    desc.width = WIDTH;
    desc.height = HEIGHT;
    char err[256] = { 0 };
    dai_renderer *r = dai_render_create(&desc, err, sizeof(err));
    if (!r) { std::printf("renderer: %s\n", err); return 1; }
    std::printf("device: %s\n", dai_render_device_name(r));
    light_scene(r);
    const std::vector<dai_render_instance> scene = things(r);
    dai_result result = dai_render_still(r, scene.data(), (uint32_t)scene.size());
    if (result == DAI_OK) result = dai_render_write_ppm(r, argc > 1 ? argv[1] : "scene.ppm");
    if (result != DAI_OK) std::printf("failed: %s\n", dai_render_last_error(r));
    else std::printf("drawn: %u draws, pipelines %.0f ms\n", dai_render_last_draws(r), dai_render_pipeline_ms(r));
    dai_render_destroy(r);
    return result == DAI_OK ? 0 : 1;
}
