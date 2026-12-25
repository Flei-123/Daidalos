// A rowing boat with one person and a lantern: the only hint of how big the mark is.

#include "lake_parts.hpp"

#include <cmath>

namespace lake {
namespace {

const float LENGTH = 4.6f, HALF_WIDTH = 0.72f, HEADING = -9 * 3.14159265f / 180;
const int STATIONS = 25, ACROSS = 15;
const dai_vec3 WOOD{ 0.042f, 0.023f, 0.014f }, CLOTH{ 0.013f, 0.016f, 0.027f }, FLAME{ 1.0f, 0.30f, 0.045f };
const float FLAME_LIGHT = 64, LANTERN_INTENSITY = 4.4f, LANTERN_RANGE = 60;

struct Place {
    dai_vec3 origin;
    dai_vec3 at(dai_vec3 p) const {
        const float c = std::cos(HEADING), s = std::sin(HEADING);
        return { origin.x + p.x * c + p.z * s, origin.y + p.y, origin.z - p.x * s + p.z * c };
    }
};

dai_vec3 hull_point(int i, int k) {
    const float station = 2.0f * i / (STATIONS - 1) - 1, across = 2.0f * k / (ACROSS - 1) - 1;
    const float width = HALF_WIDTH * std::pow(1 - std::pow(std::fabs(station), 2.6f), 0.7f);
    const float keel = -0.16f + 0.42f * std::pow(std::fabs(station), 3.0f), gunwale = 0.36f + 0.24f * station * station;
    return { width * std::copysign(std::pow(std::fabs(across), 0.72f), across),
             keel + (gunwale - keel) * std::pow(std::fabs(across), 2.4f), -station * LENGTH / 2 };
}

dai_vec3 slope(dai_vec3 a, dai_vec3 b, dai_vec3 c, dai_vec3 d) {
    const dai_vec3 u{ b.x - a.x, b.y - a.y, b.z - a.z }, v{ d.x - c.x, d.y - c.y, d.z - c.z };
    const dai_vec3 n{ u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
    const float l = std::fmax(std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z), 1e-9f);
    return { n.x / l, n.y / l, n.z / l };
}

// Both sides of a thin shell.
Geometry hull() {
    Geometry g;
    for (float side : { 1.0f, -1.0f }) {
        const uint32_t first = (uint32_t)g.verts.size();
        for (int i = 0; i < STATIONS; ++i)
            for (int k = 0; k < ACROSS; ++k) {
                const int i0 = std::max(i - 1, 0), i1 = std::min(i + 1, STATIONS - 1);
                const int k0 = std::max(k - 1, 0), k1 = std::min(k + 1, ACROSS - 1);
                const dai_vec3 n = slope(hull_point(i0, k), hull_point(i1, k), hull_point(i, k0), hull_point(i, k1));
                dai_vertex v = {};
                v.position = hull_point(i, k);
                v.normal = { n.x * side, n.y * side, n.z * side };
                g.verts.push_back(v);
            }
        for (uint32_t i = 0; i + 1 < (uint32_t)STATIONS; ++i)
            for (uint32_t k = 0; k + 1 < (uint32_t)ACROSS; ++k) {
                const uint32_t a = first + i * ACROSS + k, b = a + ACROSS, c = a + 1, d = b + 1;
                if (side > 0) for (uint32_t v : { a, b, c, c, b, d }) g.idx.push_back(v);
                else          for (uint32_t v : { a, c, b, c, d, b }) g.idx.push_back(v);
            }
    }
    return g;
}

dai_quat turn_up_to(dai_vec3 d) {
    const dai_quat q{ d.z, 0, -d.x, 1 + d.y };
    const float l = std::sqrt(q.x * q.x + q.z * q.z + q.w * q.w);
    return l > 1e-4f ? dai_quat{ q.x / l, 0, q.z / l, q.w / l } : dai_quat{ 1, 0, 0, 0 };
}

dai_render_instance limb(const Place &place, dai_vec3 from, dai_vec3 to, float radius, dai_vec3 color) {
    from = place.at(from); to = place.at(to);
    const dai_vec3 d{ to.x - from.x, to.y - from.y, to.z - from.z };
    const float length = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    dai_render_instance in = dai_render_instance_default();
    in.mesh = DAI_MESH_CAPSULE;
    in.position = { (from.x + to.x) / 2, (from.y + to.y) / 2, (from.z + to.z) / 2 };
    in.rotation = turn_up_to({ d.x / length, d.y / length, d.z / length });
    in.scale = { radius, radius, radius };
    in.param = length / 2;
    in.color = color;
    return in;
}

void add_rower(const Place &p, std::vector<dai_render_instance> *out) {
    out->push_back(limb(p, { 0, 0.34f, 0.80f }, { 0, 0.98f, 0.70f }, 0.20f, CLOTH));
    out->push_back(limb(p, { 0, 1.24f, 0.68f }, { 0, 1.32f, 0.67f }, 0.115f, CLOTH));
    for (float side : { -1.0f, 1.0f }) {
        out->push_back(limb(p, { 0.20f * side, 0.90f, 0.70f }, { 0.34f * side, 0.62f, 0.32f }, 0.062f, CLOTH));
        out->push_back(limb(p, { 0.14f * side, 0.33f, 0.78f }, { 0.15f * side, 0.36f, 0.25f }, 0.085f, CLOTH));
        out->push_back(limb(p, { 0.22f * side, 0.64f, 0.32f }, { 2.05f * side, -0.02f, 0.05f }, 0.022f, WOOD));
    }
}

} // namespace

bool add_boat(dai_renderer *r, dai_vec3 at, Scene *scene) {
    const Place place{ at };
    dai_render_instance shell = dai_render_instance_default();
    shell.mesh = upload(r, { hull() }, {});
    if (!shell.mesh) return false;
    shell.position = at;
    shell.rotation = { 0, std::sin(HEADING / 2), 0, std::cos(HEADING / 2) };
    shell.color = WOOD;
    scene->instances.push_back(shell);
    for (float z : { 0.9f, -0.35f })
        scene->instances.push_back(limb(place, { -0.6f, 0.24f, z }, { 0.6f, 0.24f, z }, 0.07f, WOOD));
    add_rower(place, &scene->instances);

    dai_material_desc flame = dai_material_desc_default();
    flame.emissive = { FLAME.x * FLAME_LIGHT, FLAME.y * FLAME_LIGHT, FLAME.z * FLAME_LIGHT };
    dai_render_instance lantern = limb(place, { 0, 0.80f, -1.62f }, { 0, 0.88f, -1.62f }, 0.055f, { 0, 0, 0 });
    lantern.material = dai_render_material_create(r, &flame);
    lantern.flags |= DAI_RI_NO_SHADOW;
    scene->instances.push_back(lantern);
    scene->instances.push_back(limb(place, { 0, 0.30f, -1.66f }, { 0, 0.98f, -1.66f }, 0.012f, WOOD));
    scene->lights.push_back(dai_light_point(place.at({ 0, 0.95f, -1.55f }), FLAME, LANTERN_INTENSITY, LANTERN_RANGE));
    return true;
}

} // namespace lake
