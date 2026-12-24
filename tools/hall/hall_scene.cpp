#include "hall_scene.hpp"
#include "dai_reflection_probes.h"
#include "marble.hpp"

#include <cmath>

namespace hall {
namespace {

const float kHalfWidth = 2.6f, kHeight = 3.3f, kLength = 15.0f;
const float kBay = 3.0f;                // distance between two pilasters
const float kSlab = 0.1f;               // half thickness of walls, floor, ceiling
const dai_vec3 kLampColor = { 1.0f, 0.62f, 0.30f };
const dai_vec3 kWhite = { 1, 1, 1 };

struct Materials {
    dai_material marble, plaster, wood, brass, mirror, glass, lamp, porcelain;
};

dai_material_desc plain(dai_vec3 color, float roughness, float metallic = 0.0f) {
    dai_material_desc d = dai_material_desc_default();
    d.base_color = color;
    d.roughness = roughness;
    d.metallic = metallic;
    return d;
}

Materials create_materials(dai_renderer *r) {
    Materials m;
    const std::vector<uint8_t> tiles = marble_tiles(kMarblePixels);
    dai_material_desc floor = plain(kWhite, 0.10f);
    floor.base_color_tex = dai_render_texture_create(r, tiles.data(), kMarblePixels, kMarblePixels, DAI_TEXTURE_COLOR_MAP);
    floor.flags = DAI_MAT_TRIPLANAR;
    floor.triplanar_scale = 1.3f;       // two tiles
    m.marble = dai_render_material_create(r, &floor);

    dai_material_desc d = plain({ 0.46f, 0.36f, 0.27f }, 0.92f);
    m.plaster = dai_render_material_create(r, &d);
    d = plain({ 0.16f, 0.075f, 0.035f }, 0.45f);
    m.wood = dai_render_material_create(r, &d);
    d = plain({ 0.80f, 0.58f, 0.28f }, 0.35f, 1.0f);
    m.brass = dai_render_material_create(r, &d);
    d = plain({ 0.92f, 0.93f, 0.95f }, 0.03f, 1.0f);
    m.mirror = dai_render_material_create(r, &d);
    d = plain({ 0.02f, 0.03f, 0.035f }, 0.04f);
    m.glass = dai_render_material_create(r, &d);
    d = plain({ 0.9f, 0.8f, 0.6f }, 0.6f);
    d.emissive = { 5.0f, 3.0f, 1.4f };
    m.lamp = dai_render_material_create(r, &d);
    d = plain({ 0.62f, 0.66f, 0.72f }, 0.25f);
    m.porcelain = dai_render_material_create(r, &d);
    return m;
}

class Builder {
public:
    explicit Builder(Scene *out) : scene(out) {}

    dai_render_instance &add(uint32_t mesh, dai_vec3 at, dai_vec3 half, dai_material material) {
        dai_render_instance in = dai_render_instance_default();
        in.mesh = mesh;
        in.position = at;
        in.scale = half;
        in.color = kWhite;
        in.material = material;
        scene->instances.push_back(in);
        return scene->instances.back();
    }
    void box(dai_vec3 at, dai_vec3 half, dai_material material) { add(DAI_MESH_BOX, at, half, material); }

private:
    Scene *scene;
};

void build_shell(Builder &b, const Materials &m) {
    const float mid = -kLength * 0.5f, half = kLength * 0.5f;
    b.box({ 0, -kSlab, mid }, { kHalfWidth, kSlab, half }, m.marble);
    b.box({ 0, kHeight + kSlab, mid }, { kHalfWidth, kSlab, half }, m.plaster);
    b.box({ 0, kHeight * 0.5f, -kLength - kSlab }, { kHalfWidth, kHeight * 0.5f, kSlab }, m.plaster);
    for (float side : { -1.0f, 1.0f }) {
        const float x = side * (kHalfWidth + kSlab);
        b.box({ x, kHeight * 0.5f, mid }, { kSlab, kHeight * 0.5f, half }, m.plaster);
        b.box({ x - side * 0.12f, 0.5f, mid }, { 0.03f, 0.5f, half }, m.wood);      // panelling
        b.box({ x - side * 0.13f, 0.08f, mid }, { 0.05f, 0.08f, half }, m.wood);    // skirting
        b.box({ x - side * 0.14f, 1.02f, mid }, { 0.06f, 0.025f, half }, m.wood);   // rail
        for (float z = -kBay * 0.5f; z > -kLength; z -= kBay)
            b.box({ x - side * 0.16f, kHeight * 0.5f, z }, { 0.10f, kHeight * 0.5f, 0.17f }, m.plaster);
    }
}

void add_wall_lamp(Builder &b, Scene *s, const Materials &m, float side, float z) {
    const float x = side * (kHalfWidth - 0.14f);
    b.box({ x + side * 0.07f, 1.95f, z }, { 0.05f, 0.11f, 0.05f }, m.brass);
    b.add(DAI_MESH_SPHERE, { x, 2.08f, z }, { 0.085f, 0.085f, 0.085f }, m.lamp).flags |= DAI_RI_NO_SHADOW;
    s->lights.push_back(dai_light_point({ x - side * 0.12f, 2.1f, z }, kLampColor, 0.42f, 5.5f));
}

void build_mirrors(Builder &b, const Materials &m) {
    // on the right wall, standing on the rail, and a glazed picture opposite
    const float x = kHalfWidth - 0.03f;
    b.box({ x, 1.80f, -kBay * 1.55f }, { 0.03f, 0.72f, 0.52f }, m.brass);
    b.box({ x - 0.025f, 1.80f, -kBay * 1.55f }, { 0.015f, 0.66f, 0.46f }, m.mirror);
    b.box({ -x, 1.75f, -kBay * 1.5f }, { 0.03f, 0.50f, 0.68f }, m.wood);
    b.box({ -x + 0.025f, 1.75f, -kBay * 1.5f }, { 0.015f, 0.44f, 0.62f }, m.glass);
    b.box({ 0, 1.55f, -kLength + 0.02f }, { 0.95f, 1.25f, 0.03f }, m.brass);
    b.box({ 0, 1.55f, -kLength + 0.05f }, { 0.88f, 1.18f, 0.02f }, m.mirror);
}

void add_table(Builder &b, const Materials &m, float x, float z) {
    b.box({ x, 0.74f, z }, { 0.42f, 0.025f, 0.62f }, m.wood);
    for (float sx : { -1.0f, 1.0f })
        for (float sz : { -1.0f, 1.0f })
            b.box({ x + sx * 0.36f, 0.36f, z + sz * 0.55f }, { 0.03f, 0.36f, 0.03f }, m.wood);
    b.add(DAI_MESH_SPHERE, { x, 0.93f, z - 0.1f }, { 0.16f, 0.17f, 0.16f }, m.porcelain);
    b.add(DAI_MESH_CYLINDER, { x, 1.13f, z - 0.1f }, { 0.05f, 0.09f, 0.05f }, m.porcelain);
    b.add(DAI_MESH_CONE, { x + 0.12f, 0.86f, z + 0.35f }, { 0.08f, 0.10f, 0.08f }, m.brass);
}

void add_chair(Builder &b, const Materials &m, float x, float z) {
    b.box({ x, 0.45f, z }, { 0.24f, 0.03f, 0.24f }, m.wood);
    b.box({ x + 0.22f, 0.82f, z }, { 0.02f, 0.34f, 0.24f }, m.wood);
    for (float sx : { -0.21f, 0.21f })
        for (float sz : { -0.21f, 0.21f }) b.box({ x + sx, 0.21f, z + sz }, { 0.022f, 0.21f, 0.022f }, m.wood);
}

} // namespace

Scene build(dai_renderer *r) {
    const Materials m = create_materials(r);
    Scene s;
    Builder b(&s);
    s.lights.push_back(dai_light_spot({ 0, 0, 0 }, { 0, 0, -1 }, { 1.0f, 0.95f, 0.85f }, 55.0f, 18.0f, 10.0f, 21.0f));
    build_shell(b, m);
    build_mirrors(b, m);
    for (float z = -kBay; z > -kLength + 1.0f; z -= kBay)
        for (float side : { -1.0f, 1.0f }) add_wall_lamp(b, &s, m, side, z);
    add_table(b, m, -1.55f, -5.2f);
    add_table(b, m, 1.75f, -8.6f);
    add_chair(b, m, 0.75f, -5.0f);
    add_chair(b, m, 1.4f, -7.2f);
    return s;
}

void set_view(dai_renderer *r, Scene *s, float travel) {
    const dai_vec3 eye = { 0.35f, 1.62f, -0.7f - travel }, target = { -0.15f, 0.95f, -6.5f - travel };
    dai_render_camera(r, eye, target, { 0, 1, 0 }, 62.0f, 0.1f, 60.0f);
    dai_render_sky(r, 0);
    dai_render_clear_color(r, 0.005f, 0.006f, 0.01f);
    dai_render_sun(r, { 0.2f, 1.0f, 0.3f }, { 0.5f, 0.6f, 1.0f }, 0.0f);
    dai_render_ambient(r, { 0.16f, 0.17f, 0.24f }, { 0.11f, 0.085f, 0.065f }, 0.35f);
    dai_render_fog(r, 0.0f, { 0, 0, 0 });
    dai_render_exposure(r, 1.0f);

    // held at the right hip, so its shadows are seen from the side
    dai_light &flash = s->lights[0];
    flash.position = { eye.x + 0.32f, eye.y - 0.35f, eye.z };
    flash.direction = { target.x - flash.position.x, 0.75f - flash.position.y, target.z + 1.2f - flash.position.z };
    dai_render_lights(r, s->lights.data(), (uint32_t)s->lights.size());
}

bool take_reflections(dai_renderer *r, const Scene &s) {
    dai_render_lights(r, s.lights.data() + 1, (uint32_t)s.lights.size() - 1);   // the flashlight moves
    const dai_reflection_probe hall_box = { { 0, kHeight * 0.5f, -kLength * 0.5f }, { 0, 0, 0, 1 },
                                            { 2 * kHalfWidth, kHeight, kLength } };
    return dai_render_reflection_probes(r, &hall_box, 1, s.instances.data(), (uint32_t)s.instances.size()) == DAI_OK;
}

} // namespace hall
