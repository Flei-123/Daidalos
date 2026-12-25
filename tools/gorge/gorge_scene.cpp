#include "gorge_scene.hpp"
#include "gorge_land.hpp"
#include "gorge_meshes.hpp"
#include "land/scatter_rules.hpp"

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

dai_material matt(dai_renderer *r, dai_vec3 color) {
    dai_material_desc d = dai_material_desc_default();
    d.base_color = color;
    return dai_render_material_create(r, &d);
}

// Copies of a mesh all over the land where `rules` allow them, `lift` above it.
void plant(dai_renderer *r, const dailand::Ground &ground, dai_mesh mesh, dai_vec3 color, float lift,
           dailand::ScatterRules rules) {
    rules.size_x = rules.size_z = ground.map->size();
    float density = 0;
    const std::vector<dai_scatter_place> places = dailand::scatter_by_rule(rules, ground, ground.node, &density);
    const dai_render_part part{ mesh, matt(r, color), { 0, lift, 0 }, { 0, 0, 0, 1 }, { 1, 1, 1 } };
    dai_scatter_desc d{};
    d.places = places.data();
    d.count = (uint32_t)places.size();
    d.parts = &part;
    d.part_count = 1;
    dai_render_scatter_create(r, &d);
}

void plant_forest(dai_renderer *r, const dailand::Ground &ground) {
    dailand::ScatterRules rules;
    rules.density = 420;
    rules.slope = 47;
    rules.low = 0.6f;
    rules.high = 60;
    rules.smallest = 1.4f;
    rules.largest = 3.4f;
    rules.tint = 0.25f;
    plant(r, ground, upload(r, { conifer(8), conifer(5), conifer(3) }, { 0.14f, 0.05f }), { 0.048f, 0.119f, 0.062f }, 0.9f, rules);
}

void strew_boulders(dai_renderer *r, const dailand::Ground &ground) {
    dailand::ScatterRules rules;
    rules.density = 170;
    rules.slope = 50;
    rules.low = -1.5f;
    rules.high = 5;
    rules.smallest = 0.6f;
    rules.largest = 2.8f;
    rules.tint = 0.2f;
    rules.seed = 2;
    plant(r, ground, upload(r, { rock(2), rock(1), rock(0) }, { 0.09f, 0.03f }), { 0.22f, 0.20f, 0.18f }, 0.15f, rules);
}

// Distance from the gorge's centre line at which the rock reaches height `y`.
float face_distance(float z, float side, float y) {
    float inner = 0.0f, outer = lake_half_width(z) + 60.0f;
    for (int i = 0; i < 20; ++i) {
        float mid = (inner + outer) * 0.5f;
        if (height(centre_x(z) + side * mid, z) < y) inner = mid;
        else outer = mid;
    }
    return inner;
}

dai_particle droplet(dai_vec3 at, float size, float alpha) {
    dai_particle p = {};
    p.position = at;
    p.size = size;
    p.color = { 0.62f, 0.70f, 0.78f };
    p.alpha = alpha;
    return p;
}

// Water running down the wall into a cloud of spray. Every droplet has a fixed
// place, so two renders of the same view are identical.
void add_fall(Scene *s, float z, float side, Dice &dice) {
    const float top = 30.0f;
    for (int i = 0; i < 900; ++i) {
        float t = dice(), y = top * (1.0f - t * t);
        float at_z = z + dice.range(-1.0f, 1.0f) * (1.0f + 2.5f * t);
        float x = centre_x(at_z) + side * (face_distance(at_z, side, y) - dice.range(0.6f, 1.8f));
        s->spray.push_back(droplet({ x, y, at_z }, dice.range(0.7f, 1.7f), dice.range(0.2f, 0.45f)));
    }
    float foot = centre_x(z) + side * (face_distance(z, side, 0.3f) - 2.0f);
    for (int i = 0; i < 140; ++i)
        s->spray.push_back(droplet({ foot + dice.range(-3.5f, 3.5f), dice.range(0.2f, 2.6f) * dice(), z + dice.range(-4.5f, 4.5f) },
                                   dice.range(2.0f, 4.5f), dice.range(0.05f, 0.14f)));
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

dailand::Heights land() {
    dailand::Heights map;
    map.samples = kLandSamples;
    for (uint32_t j = 0; j < kLandSamples; ++j)
        for (uint32_t i = 0; i < kLandSamples; ++i)
            map.values.push_back(height((float)i - kHalfWidth, kFarZ + (float)j));
    return map;
}

void add_land(dai_renderer *r, const dailand::Ground &ground) {
    dai_terrain_desc d = {};
    d.heights = ground.map->values.data();
    d.samples = ground.map->samples;
    d.spacing = ground.map->spacing;
    d.origin = ground.origin();
    d.layers[0] = { { 0.085f, 0.105f, 0.048f }, 0, 5.0f, 0.95f };    // forest floor
    d.layers[1] = { { 0.230f, 0.200f, 0.175f }, 0, 6.0f, 0.90f };    // rock
    d.layers[2] = { { 0.250f, 0.215f, 0.150f }, 0, 3.0f, 0.85f };    // shore gravel
    d.layers[3] = { { 0.130f, 0.125f, 0.055f }, 0, 4.0f, 0.95f };    // dry grass
    d.shore_height = kWaterLevel;
    dai_render_terrain(r, &d);
}

} // namespace

Scene build(dai_renderer *r) {
    Scene s;
    const dailand::Heights map = land();
    const dailand::Ground ground{ &map, { 0, 0, (kNearZ + kFarZ) * 0.5f } };
    add_land(r, ground);
    plant_forest(r, ground);
    strew_boulders(r, ground);
    Dice dice;
    add_fall(&s, -62.0f, -1.0f, dice);
    add_fall(&s, -96.0f, 1.0f, dice);
    add_dragon(&s);
    return s;
}

void add_lake(dai_renderer *r, float time) {
    dai_water_desc w = {};
    w.level = kWaterLevel;
    w.min_x = -90.0f; w.max_x = 90.0f;
    w.min_z = kFarZ; w.max_z = kNearZ;
    w.shallow_color = { 0.060f, 0.130f, 0.105f };
    w.deep_color = { 0.006f, 0.028f, 0.040f };
    w.deep_at = 4.5f;
    w.shore_fade = 0.9f;
    w.ripple_size = 14.0f;
    w.ripple_strength = 0.045f;
    w.flow = { 0.15f, 0.45f };
    w.time = time;
    dai_render_water(r, &w);
}

void set_view(dai_renderer *r, const Scene &scene, float travel) {
    add_lake(r, 3.0f + travel / 20.0f);
    dai_vec3 eye = { centre_x(22.0f - travel) + 0.5f, 19.0f, 22.0f - travel };
    dai_vec3 look = { centre_x(-50.0f - travel), 7.0f, -50.0f - travel };
    dai_render_camera(r, eye, look, { 0, 1, 0 }, 62.0f, 0.5f, 600.0f);
    dai_render_sun(r, { -0.22f, 0.30f, -0.93f }, { 1.0f, 0.68f, 0.40f }, 2.6f);
    dai_render_ambient(r, { 0.23f, 0.34f, 0.55f }, { 0.20f, 0.17f, 0.14f }, 0.75f);
    dai_render_fog(r, 0.0052f, { 0.62f, 0.56f, 0.55f });
    dai_render_exposure(r, 0.75f);
    dai_render_shadow_extent(r, 60.0f);
    dai_render_particles(r, scene.spray.data(), (uint32_t)scene.spray.size());
}

} // namespace gorge
