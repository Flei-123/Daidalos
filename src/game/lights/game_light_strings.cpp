// Strings of lights (docs/LIGHT_STRINGS.md). One string is at most four draws
// however many bulbs it has: the wire, two groups that flicker on their own and
// the dead bulbs. A few real lamps along it light what is around.
#include "../game_state.hpp"

#include "../shapes/mesh_data.hpp"
#include "light_string_shape.hpp"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

enum { WIRE, DEAD, LIT, PARTS = LIT + 2 };
static_assert(PARTS <= WornMeshes::PARTS, "too many parts");
const int FLICKER_GROUPS = 2;
const float WIRE_THICK = 0.008f;            // metres, half
const float BULB_TALL = 1.35f;              // a bulb is taller than wide
const dai_vec3 WIRE_COLOR{ 0.02f, 0.02f, 0.02f };
const dai_vec3 GLASS_COLOR{ 0.12f, 0.11f, 0.10f };

// A drawn out octahedron: eight triangles read as a glowing bulb.
void add_bulb(MeshData &mesh, dai_vec3 at, float size) {
    const dai_vec3 ways[4] = { { 1, 0, 0 }, { 0, 0, -1 }, { -1, 0, 0 }, { 0, 0, 1 } };
    for (float up : { 1.0f, -1.0f })
        for (int i = 0; i < 4; ++i) {
            const dai_vec3 a = ways[i], b = ways[(i + 1) % 4], tip{ 0, up, 0 };
            const auto put = [&](dai_vec3 d) {
                return dai_vec3{ at.x + d.x * size, at.y + d.y * size * BULB_TALL, at.z + d.z * size };
            };
            if (up > 0) mesh.triangle(put(a), put(b), put(tip), a, b, tip);
            else mesh.triangle(put(b), put(a), put(tip), b, a, tip);
        }
}

// A three sided tube along any direction; seen from anywhere it has width.
void add_wire(MeshData &mesh, dai_vec3 a, dai_vec3 b) {
    const dai_vec3 run{ b.x - a.x, b.y - a.y, b.z - a.z };
    const float level = std::hypot(run.x, run.z);
    const dai_vec3 side = level > 1e-4f ? dai_vec3{ -run.z / level, 0, run.x / level } : dai_vec3{ 1, 0, 0 };
    dai_vec3 over{ side.y * run.z - side.z * run.y, side.z * run.x - side.x * run.z, side.x * run.y - side.y * run.x };
    const float length = std::max(1e-4f, std::hypot(over.x, std::hypot(over.y, over.z)));
    over = { over.x / length, over.y / length, over.z / length };
    const auto way = [&](float angle) {
        const float c = std::cos(angle), d = std::sin(angle);
        return dai_vec3{ side.x * c + over.x * d, side.y * c + over.y * d, side.z * c + over.z * d };
    };
    const auto at = [](dai_vec3 p, dai_vec3 d) {
        return dai_vec3{ p.x + d.x * WIRE_THICK, p.y + d.y * WIRE_THICK, p.z + d.z * WIRE_THICK };
    };
    for (int i = 0; i < 3; ++i) {
        const dai_vec3 m = way(i * 2.0944f), n = way((i + 1) * 2.0944f);
        mesh.triangle(at(a, m), at(b, m), at(b, n), m, m, n);
        mesh.triangle(at(a, m), at(b, n), at(a, n), m, n, n);
    }
}

StringSpec spec_of(const dai_node_desc &r) {
    return { r.lights_points, r.lights_ring, r.lights_sag, r.lights_spacing };
}

size_t lit_count(const dai_node_desc &r, size_t bulbs) {
    return (size_t)std::lround(std::min(std::max(r.lights_lit, 0.0f), 1.0f) * bulbs);
}

std::string key_of(const dai_node_desc &r) {
    char key[128];
    std::snprintf(key, sizeof(key), "%g|%g|%g|%g|%g|%g|%d|", r.lights_ring, r.lights_sag, r.lights_spacing, r.lights_size,
                  r.lights_broken, std::round(r.lights_lit * 1000), r.lights_flicker > 0);
    return std::string(key) + r.lights_points;
}

void build(dai_node node, const dai_node_desc &r, WornMeshes *worn) {
    const StringShape shape = string_shape(spec_of(r));
    MeshData parts[PARTS];
    for (const std::vector<dai_vec3> &wire : shape.wires)
        for (size_t i = 0; i + 1 < wire.size(); ++i) add_wire(parts[WIRE], wire[i], wire[i + 1]);
    const size_t lit = lit_count(r, shape.bulbs.size());
    const size_t groups = r.lights_flicker > 0 ? FLICKER_GROUPS : 1;       // a steady string is one draw less
    for (size_t i = 0; i < shape.bulbs.size(); ++i) {
        const bool dead = i >= lit || bulb_chance(node, (uint32_t)i) < r.lights_broken;
        dai_vec3 at = shape.bulbs[i];
        at.y -= r.lights_size * BULB_TALL;              // it hangs below the wire
        add_bulb(parts[dead ? DEAD : LIT + (int)(i % groups)], at, r.lights_size);
        if (!dead) worn->marks.push_back(at);
    }
    for (int i = 0; i < PARTS; ++i) worn->meshes[i] = parts[i].upload(state().renderer);
}

dai_material_desc look_of(int part, const dai_node_desc &r, float breath) {
    dai_material_desc look = dai_material_desc_default();
    look.base_color = part == WIRE ? WIRE_COLOR : GLASS_COLOR;
    look.roughness = 0.4f;
    if (part < LIT) return look;
    const float glow = r.lights_brightness * breath;
    look.emissive = { r.lights_color.x * glow, r.lights_color.y * glow, r.lights_color.z * glow };
    return look;
}

// A flickering lamp of the same kind as a light node's, so fire and bulbs agree.
float breath_of(const dai_node_desc &r, uint32_t id, double moment) {
    dai_light probe{};
    probe.intensity = 1;
    if (r.lights_flicker > 0) dai_lights_host_burn(r.lights_flicker, id, moment, &probe);
    return probe.intensity;
}

void shine(dai_node node, const dai_node_desc &r, double moment, WornMeshes *worn) {
    for (int i = 0; i < PARTS; ++i)
        if (worn->meshes[i]) worn->wear(state().renderer, i, look_of(i, r, breath_of(r, node * 7 + i, moment)));
}

void add_lamps(dai_node node, const dai_node_desc &r, const WornMeshes &worn, double moment, std::vector<dai_light> *lamps) {
    const size_t shining = worn.marks.size();
    const int count = std::min<int>(r.lights_lamps, (int)shining);
    for (int i = 0; i < count; ++i) {
        const dai_vec3 local = rotate(worn.rotation, worn.marks[(size_t)((i + 0.5f) * shining / count)]);
        const dai_vec3 at{ worn.position.x + local.x, worn.position.y + local.y, worn.position.z + local.z };
        // as bright together as the bulbs they stand for
        const float power = r.lights_brightness * 0.08f * std::sqrt((float)shining / count) * breath_of(r, node + i, moment);
        lamps->push_back(dai_light_point(at, r.lights_color, power, r.lights_range));
    }
}

bool shown(const dai_node_desc &r) { return r.lights && !r.disabled; }

}  // namespace

void apply_light_strings(const std::vector<dai_node> &nodes, double moment, std::vector<dai_light> *lamps) {
    State &g = state();
    std::vector<WornMeshes> kept;
    for (dai_node node : nodes) {
        dai_node_desc r{};
        if (dai_doc_get(g.doc, node, &r) != DAI_OK || !shown(r)) continue;
        bool made = false;
        kept.push_back(take_worn(g.strings_of_light, node, key_of(r), &made));
        WornMeshes &worn = kept.back();
        if (made) build(node, r, &worn);
        place_worn(node, &worn);
        shine(node, r, moment, &worn);
        add_lamps(node, r, worn, moment, lamps);
    }
    g.strings_of_light.swap(kept);
    for (WornMeshes &gone : kept) gone.release(g.renderer);
}

}  // namespace daigame
