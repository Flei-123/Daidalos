// Edge-lit glass (docs/LIGHTING.md): a node with a glow wears copies of its
// model's parts whose materials glow, and two lamps carry that light into the
// scene. All of it follows glow.brightness, frame by frame.
#include "game_state.hpp"

#include "glow_plate.hpp"

#include "dai_baked_light.h"
#include "dai_glow.h"

#include <algorithm>
#include <cmath>

namespace daigame {
namespace {

const uint32_t MAP_SIZE = 1024;
const float CORE_ROUGHNESS = 0.6f;

dai_vec3 scaled(const dai_vec3 &v, float k) { return dai_vec3{ v.x * k, v.y * k, v.z * k }; }
dai_vec3 sum(const dai_vec3 &a, const dai_vec3 &b) { return dai_vec3{ a.x + b.x, a.y + b.y, a.z + b.z }; }

// Everything the map and the meshes depend on.
std::string key_of(const dai_node_desc &r) {
    char key[512];
    std::snprintf(key, sizeof(key), "%s|%g %g %g|%g %g %g|%g|%g", r.asset, r.glow_body.x, r.glow_body.y, r.glow_body.z,
                  r.glow_edge.x, r.glow_edge.y, r.glow_edge.z, r.glow_reach, r.glow_sheet);
    return key;
}

// The plate's own mesh with the map laid flat over its front.
struct CoreMesh {
    std::vector<dai_vertex> vertices;
    std::vector<uint32_t> indices;
    std::vector<dai_vec3> points;       // in the space of the model

    bool read(const dai_render_part &part) {
        dai_renderer *r = state().renderer;
        uint32_t vertex_count = 0, index_count = 0;
        if (!dai_render_mesh_read(r, part.mesh, 0, nullptr, &vertex_count, nullptr, &index_count, nullptr)) return false;
        vertices.resize(vertex_count);
        indices.resize(index_count);
        dai_render_mesh_read(r, part.mesh, 0, vertices.data(), &vertex_count, indices.data(), &index_count, nullptr);
        for (const dai_vertex &v : vertices) {
            const dai_vec3 p{ v.position.x * part.scale.x, v.position.y * part.scale.y, v.position.z * part.scale.z };
            points.push_back(sum(rotate(part.rotation, p), part.position));
        }
        return true;
    }

    void lay_map(const GlowPlate &plate) {
        for (size_t i = 0; i < vertices.size(); ++i) {
            vertices[i].u = (points[i].x - plate.middle.x) / plate.extent + 0.5f;
            vertices[i].v = (points[i].y - plate.middle.y) / plate.extent + 0.5f;
        }
    }
};

bool dress_core(const dai_node_desc &r, const dai_render_part &part, GlowPiece *piece, GlowPlate *plate) {
    dai_renderer *renderer = state().renderer;
    CoreMesh mesh;
    if (!mesh.read(part) || !read_glow_plate(mesh.points, mesh.indices, plate)) return false;
    mesh.lay_map(*plate);
    std::vector<uint8_t> px((size_t)MAP_SIZE * MAP_SIZE * 4);
    const dai_glow_look look{ r.glow_body, r.glow_edge, r.glow_reach, r.glow_sheet };
    piece->strength = dai_glow_map(plate->outline.data(), (uint32_t)plate->outline.size(), plate->extent, &look, MAP_SIZE, px.data());
    piece->map = dai_render_texture_create(renderer, px.data(), MAP_SIZE, MAP_SIZE, DAI_TEXTURE_COLOR_MAP);
    piece->mesh = dai_render_mesh_create(renderer, mesh.vertices.data(), (uint32_t)mesh.vertices.size(), mesh.indices.data(),
                                         (uint32_t)mesh.indices.size());
    piece->look = dai_material_desc_default();
    piece->look.base_color = dai_vec3{ 0, 0, 0 };
    piece->look.roughness = CORE_ROUGHNESS;
    piece->look.emissive_tex = piece->map;
    return true;
}

// The glass around the core stays the model's own and carries light at its bevels.
void dress_shell(const dai_material_surface &surface, GlowPiece *piece) {
    piece->shell = true;
    piece->look = dai_material_desc_default();
    piece->look.base_color = surface.albedo;
    piece->look.roughness = surface.roughness;
    piece->look.transparency = surface.transparency;
    piece->look.emissive_rim = 1;
}

void dress(const dai_node_desc &r, WornGlow *worn) {
    worn->parts = model_parts(r.asset);
    for (dai_render_part &part : worn->parts) {
        GlowPiece piece;
        dai_material_surface surface{};
        dai_render_material_surface(state().renderer, part.material, &surface);
        if (surface.transparency > 0) dress_shell(surface, &piece);
        else if (!dress_core(r, part, &piece, &worn->plate)) continue;
        piece.material = dai_render_material_create(state().renderer, &piece.look);
        part.material = piece.material;
        if (piece.mesh) part.mesh = piece.mesh;
        worn->pieces.push_back(piece);
    }
    if (worn->plate.outline.empty()) log("glow '%s': '%s' has no solid plate that faces +z", r.name, r.asset);
}

void light_up(const dai_node_desc &r, WornGlow *worn) {
    for (GlowPiece &piece : worn->pieces) {
        const float strength = std::max(piece.strength * r.glow_brightness, 0.0f);
        piece.look.emissive = piece.shell ? scaled(r.glow_edge, std::max(r.glow_brightness * r.glow_rim, 0.0f))
                                          : dai_vec3{ strength, strength, strength };
        dai_render_material_update(state().renderer, piece.material, &piece.look);
    }
}

void add_lamps(dai_node node, const dai_node_desc &r, const GlowPlate &plate, std::vector<dai_light> *lamps) {
    if (r.glow_brightness <= 0 || plate.outline.empty()) return;
    dai_vec3 at{}, scale{ 1, 1, 1 };
    dai_quat turn{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, node, &at, &turn, &scale);
    live_transform(node, &at, &turn);
    const dai_vec3 middle{ plate.middle.x * scale.x, plate.middle.y * scale.y, plate.middle.z * scale.z };
    dai_glow_plate p{};
    p.center = sum(at, rotate(turn, middle));
    p.front = rotate(turn, dai_vec3{ 0, 0, 1 });
    p.right = rotate(turn, dai_vec3{ 1, 0, 0 });
    p.depth = plate.depth * std::fabs(scale.z);
    p.size = r.glow_size > 0 ? r.glow_size : std::sqrt(plate.area * std::fabs(scale.x * scale.y));
    p.color = r.glow_edge;
    p.glow = r.glow_brightness;
    p.front_boost = r.glow_front;
    p.back_boost = r.glow_back;
    p.range = r.glow_range;
    dai_light pair[2];
    dai_glow_lamps(&p, pair);
    lamps->insert(lamps->end(), pair, pair + 2);
}

void release(WornGlow *worn) {
    dai_renderer *r = state().renderer;
    for (const GlowPiece &piece : worn->pieces) {
        if (piece.mesh) dai_render_mesh_destroy(r, piece.mesh);
        if (piece.material) dai_render_material_destroy(r, piece.material);
        if (piece.map) dai_render_texture_destroy(r, piece.map);
    }
    *worn = WornGlow();
}

}  // namespace

// Kept by their key over takes, like the scatters.
void apply_glows(const std::vector<dai_node> &nodes, std::vector<dai_light> *lamps) {
    State &g = state();
    if (nodes.empty() && g.glows.empty()) return;
    std::vector<WornGlow> kept;
    for (dai_node node : nodes) {
        const dai_node_desc *record = dai_doc_peek(g.doc, node);
        if (!record || !record->glow || record->hidden || record->disabled) continue;
        dai_node_desc r = *record;
        const std::string key = key_of(r);
        const auto known = std::find_if(g.glows.begin(), g.glows.end(),
                                        [&](const WornGlow &worn) { return worn.key == key && worn.node == node; });
        kept.emplace_back();
        WornGlow &worn = kept.back();
        if (known != g.glows.end()) {
            std::swap(worn, *known);
        } else {
            worn.key = key;
            worn.node = node;
            dress(r, &worn);
        }
        r.glow_brightness *= power_level(node);
        light_up(r, &worn);
        add_lamps(node, r, worn.plate, lamps);
        // every frame: whenever the scene rebuilds the entity it wears the model again
        if (const dai_entity e = dai_doc_sync_entity(g.sync, node))
            dai_scene_set_parts(g.scene, e, worn.parts.data(), (uint32_t)worn.parts.size());
    }
    g.glows.swap(kept);
    for (WornGlow &gone : kept) {
        if (gone.key.empty()) continue;
        if (const dai_entity e = dai_doc_sync_entity(g.sync, gone.node)) {
            dai_node_desc r{};
            const std::vector<dai_render_part> plain =
                dai_doc_get(g.doc, gone.node, &r) == DAI_OK ? model_parts(r.asset) : std::vector<dai_render_part>();
            dai_scene_set_parts(g.scene, e, plain.data(), (uint32_t)plain.size());
        }
        release(&gone);
    }
}

void release_glows() {
    for (WornGlow &worn : state().glows) release(&worn);
    state().glows.clear();
}

}  // namespace daigame
