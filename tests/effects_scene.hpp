// The small room the render effect tests look at. It uses nothing newer than
// the effects themselves, because tests/data/effects_off.ppm is this very view
// drawn by the renderer from before they existed (commit c299ec0).
#ifndef DAI_TEST_EFFECTS_SCENE_HPP
#define DAI_TEST_EFFECTS_SCENE_HPP

#include "dai_render.h"

#include <cstdint>
#include <vector>

namespace effects_scene {

const uint32_t kWidth = 160, kHeight = 90;

struct Room {
    std::vector<dai_render_instance> parts;
    dai_light lamp = dai_light_spot({ 2.2f, 2.4f, 1.5f }, { -2.2f, -2.2f, -2.4f }, { 1.0f, 0.9f, 0.7f },
                                    30.0f, 12.0f, 20.0f, 38.0f);

    dai_render_instance &add(dai_vec3 at, dai_vec3 half, dai_vec3 color, dai_material material = 0) {
        dai_render_instance in = dai_render_instance_default();
        in.mesh = DAI_MESH_BOX;
        in.position = at;
        in.scale = half;
        in.color = color;
        in.material = material;
        parts.push_back(in);
        return parts.back();
    }
};

inline dai_material make_material(dai_renderer *r, float roughness, dai_vec3 emissive = { 0, 0, 0 }) {
    dai_material_desc d = dai_material_desc_default();
    d.roughness = roughness;
    d.emissive = emissive;
    return dai_render_material_create(r, &d);
}

// A glossy floor, a wall behind it, a crate and a glowing block on the floor.
inline Room build(dai_renderer *r) {
    Room room;
    room.add({ 0, -0.1f, 0 }, { 6, 0.1f, 6 }, { 0.35f, 0.35f, 0.38f }, make_material(r, 0.06f));
    room.add({ 0, 2.0f, -2.1f }, { 6, 2.0f, 0.1f }, { 0.55f, 0.50f, 0.42f }, make_material(r, 0.9f));
    room.add({ -0.6f, 0.4f, -0.8f }, { 0.4f, 0.4f, 0.4f }, { 0.45f, 0.30f, 0.18f }, make_material(r, 0.7f));
    room.add({ 1.1f, 0.35f, -1.0f }, { 0.25f, 0.35f, 0.25f }, { 0.1f, 0.1f, 0.1f }, make_material(r, 0.8f, { 3.0f, 0.3f, 0.1f }));
    return room;
}

inline void set_view(dai_renderer *r, const Room &room, float side_step = 0.0f) {
    dai_render_camera(r, { 0.2f + side_step, 1.3f, 3.2f }, { side_step, 0.5f, -1.0f }, { 0, 1, 0 }, 55.0f, 0.1f, 100.0f);
    dai_render_sky(r, 0);
    dai_render_clear_color(r, 0.05f, 0.06f, 0.08f);
    dai_render_sun(r, { -0.4f, 1.0f, 0.5f }, { 1.0f, 0.95f, 0.9f }, 0.35f);
    dai_render_ambient(r, { 0.45f, 0.50f, 0.60f }, { 0.20f, 0.18f, 0.16f }, 0.6f);
    dai_render_lights(r, &room.lamp, 1);
}

} // namespace effects_scene

#endif
