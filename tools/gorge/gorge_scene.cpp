#include "gorge_scene.hpp"
#include "gorge_land.hpp"
#include "gorge_meshes.hpp"

namespace gorge {
namespace {

// A repeatable pseudo random sequence for placement.
struct Dice {
    int i = 0;
    float operator()() { ++i; return hash01(i, 7717 * (i % 113)); }
    float range(float a, float b) { return a + (b - a) * (*this)(); }
};

dai_render_instance place(uint32_t mesh, dai_vec3 at, dai_vec3 scale, dai_vec3 color, float yaw = 0) {
    dai_render_instance in = dai_render_instance_default();
    in.mesh = mesh;
    in.position = at;
    in.scale = scale;
    in.color = color;
    in.rotation = { 0, std::sin(yaw * 0.5f), 0, std::cos(yaw * 0.5f) };
    return in;
}

float slope_at(float x, float z) {
    float dx = height(x + 1, z) - height(x - 1, z), dz = height(x, z + 1) - height(x, z - 1);
    return 0.5f * std::sqrt(dx * dx + dz * dz);
}

void scatter_forest(Scene *s, dai_mesh tree, Dice &dice) {
    for (int placed = 0, tries = 0; placed < 1400 && tries < 40000; ++tries) {
        float z = dice.range(kFarZ, kNearZ - 8.0f);
        float side = dice() < 0.5f ? -1.0f : 1.0f;
        float x = centre_x(z) + side * (lake_half_width(z) + dice.range(1.0f, 46.0f));
        float y = height(x, z);
        if (y < 0.6f || slope_at(x, z) > 1.1f) continue;
        float size = dice.range(1.4f, 3.4f);
        float tint = dice.range(0.7f, 1.2f);
        s->instances.push_back(place(tree, { x, y + size * 0.9f, z }, { size, size, size },
                                     { 0.050f * tint, 0.125f * tint, 0.065f * tint }, dice.range(0, 6.28f)));
        ++placed;
    }
}

void scatter_rocks(Scene *s, dai_mesh boulder, Dice &dice) {
    for (int i = 0; i < 420; ++i) {
        float z = dice.range(kFarZ, kNearZ - 6.0f);
        float side = dice() < 0.5f ? -1.0f : 1.0f;
        bool shore = dice() < 0.6f;
        float x = centre_x(z) + side * (lake_half_width(z) + (shore ? dice.range(-6.0f, 3.0f) : dice.range(8.0f, 30.0f)));
        float size = dice.range(0.6f, shore ? 2.6f : 5.0f);
        float shade = dice.range(0.75f, 1.15f);
        s->instances.push_back(place(boulder, { x, height(x, z) + size * 0.15f, z },
                                     { size, size * dice.range(0.6f, 1.4f), size },
                                     { 0.23f * shade, 0.21f * shade, 0.19f * shade }, dice.range(0, 6.28f)));
    }
}

// Falls pour off the walls; every droplet has a fixed place, so two renders of
// the same view are identical.
void add_fall(Scene *s, float z, float side, Dice &dice) {
    float x_top = centre_x(z) + side * (lake_half_width(z) + 27.0f);
    float x_foot = centre_x(z) + side * (lake_half_width(z) - 2.0f);
    float top = height(x_top, z) * 0.9f;
    for (int i = 0; i < 700; ++i) {
        float t = dice();
        dai_particle p = {};
        p.position = { x_top + (x_foot - x_top) * std::sqrt(t) + dice.range(-0.7f, 0.7f),
                       top * (1.0f - t * t) + dice.range(-0.6f, 0.6f), z + dice.range(-1.6f, 1.6f) };
        p.size = dice.range(0.8f, 2.4f);
        p.color = { 0.75f, 0.82f, 0.88f };
        p.alpha = dice.range(0.15f, 0.4f);
        s->spray.push_back(p);
    }
}

// Stand in for the dragon: enough shape to judge the third person framing.
void add_dragon(Scene *s) {
    const dai_vec3 skin = { 0.22f, 0.045f, 0.035f }, wing = { 0.34f, 0.08f, 0.04f };
    const float z = 8.0f, y = 14.5f, x = centre_x(z);
    s->instances.push_back(place(DAI_MESH_SPHERE, { x, y, z }, { 0.8f, 0.65f, 2.0f }, skin));
    s->instances.push_back(place(DAI_MESH_SPHERE, { x, y + 0.45f, z - 2.5f }, { 0.42f, 0.4f, 0.75f }, skin));
    s->instances.push_back(place(DAI_MESH_BOX, { x, y - 0.1f, z + 2.6f }, { 0.14f, 0.12f, 1.3f }, skin));
    for (float side : { -1.0f, 1.0f }) {
        s->instances.push_back(place(DAI_MESH_BOX, { x + side * 2.0f, y + 0.35f, z - 0.2f },
                                     { 1.6f, 0.06f, 0.9f }, wing, side * -0.15f));
        s->instances.push_back(place(DAI_MESH_BOX, { x + side * 4.6f, y + 0.55f, z + 0.35f },
                                     { 1.2f, 0.04f, 0.55f }, wing, side * -0.4f));
    }
}

} // namespace

Scene build(dai_renderer *r) {
    Scene s;
    dai_mesh ground = upload(r, land(2.0f));
    dai_mesh boulder = upload(r, rock(2));
    dai_mesh tree = upload(r, conifer(7));
    Dice dice;
    s.instances.push_back(place(ground, { 0, 0, 0 }, { 1, 1, 1 }, { 0.17f, 0.17f, 0.12f }));
    // the lake: a flat dark sheet until there is a water surface
    float mid = (kNearZ + kFarZ) * 0.5f;
    s.instances.push_back(place(DAI_MESH_PLANE, { 0, kWaterLevel, mid },
                                { kHalfWidth, 1, (kNearZ - kFarZ) * 0.5f }, { 0.015f, 0.045f, 0.055f }));
    s.instances.back().roughness = 0.12f;
    s.instances.back().flags = DAI_RI_NO_SHADOW;
    scatter_forest(&s, tree, dice);
    scatter_rocks(&s, boulder, dice);
    add_fall(&s, -62.0f, -1.0f, dice);
    add_fall(&s, -128.0f, 1.0f, dice);
    add_dragon(&s);
    return s;
}

void set_view(dai_renderer *r, const Scene &scene) {
    dai_vec3 eye = { centre_x(22.0f) + 0.5f, 19.0f, 22.0f };
    dai_vec3 look = { centre_x(-50.0f), 7.0f, -50.0f };
    dai_render_camera(r, eye, look, { 0, 1, 0 }, 62.0f, 0.5f, 600.0f);
    dai_render_sun(r, { -0.22f, 0.30f, -0.93f }, { 1.0f, 0.68f, 0.40f }, 2.6f);
    dai_render_ambient(r, { 0.23f, 0.34f, 0.55f }, { 0.20f, 0.17f, 0.14f }, 0.75f);
    dai_render_fog(r, 0.0052f, { 0.62f, 0.56f, 0.55f });
    dai_render_exposure(r, 0.75f);
    dai_render_shadow_extent(r, 60.0f);
    dai_render_particles(r, scene.spray.data(), (uint32_t)scene.spray.size());
}

} // namespace gorge
