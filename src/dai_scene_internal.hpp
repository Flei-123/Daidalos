// The scene's data, shared by dai_scene.cpp (entities) and
// dai_scene_instances.cpp (what gets drawn). Not part of any public API.
#pragma once

#include "dai_scene.h"
#include "dai_vecmath.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace daiscene {

using namespace daimath;

struct Renderable {
    dai_body body = DAI_INVALID_BODY;
    // Where a body-less renderable stands. Bodies own their transform; for an
    // entity that deliberately has none (a model, not a physics object) the
    // scene keeps it instead.
    dai_vec3 tpos{ 0, 0, 0 };
    dai_quat trot{ 0, 0, 0, 1 };
    uint32_t mesh = DAI_MESH_BOX;
    dai_vec3 offset{ 0, 0, 0 };   // mesh relative to the body, body space
    dai_vec3 scale{ 1, 1, 1 };
    dai_vec3 color{ 0.8f, 0.8f, 0.8f };
    float    param = 0.0f;
    float    roughness = 1.0f;
    float    emissive = 0.0f;
    float    power = 1.0f;              // dai_scene_set_power
    uint32_t flags = 0;
    uint32_t material = 0;
    uint8_t  cracks = 0, drops = 0;     // on its glass, 255 = all over
    bool     moves = false;             // it has a body that is not static
    bool     visible = true;
    bool     alive = false;
    // The colour above was PICKED FOR IT out of the palette, not chosen by
    // anyone. That difference decides what happens when a material is put on
    // the object: see the note in dai_scene_instances.
    bool     auto_colored = false;
    std::string name;
    // compound parts, empty for simple shapes
    std::vector<dai_compound_part> parts;
    // drawable pieces of an imported model, empty unless an asset resolved to
    // more than one. Takes priority over both of the above.
    std::vector<dai_render_part> render_parts;
    // per drawn piece, empty without baked light
    std::vector<dai_lit_part> lit;
    // A body-less entity can ride on a moving body: at a fixed pose in that
    // body's frame or, with `vehicle` set, wherever one of its wheels is.
    dai_body    carrier = DAI_INVALID_BODY;
    dai_vec3    carried_position{ 0, 0, 0 };
    dai_quat    carried_rotation{ 0, 0, 0, 1 };
    dai_vehicle vehicle = DAI_INVALID_VEHICLE;
    uint32_t    wheel = 0;
};

// collision shape -> mesh, scale and capsule parameter
void shape_to_mesh(int shape, dai_vec3 he, uint32_t *mesh, dai_vec3 *scale, float *param);

}  // namespace daiscene

struct dai_scene {
    dai_world *world = nullptr;
    std::vector<daiscene::Renderable> ents;                       // index 0 unused
    std::unordered_map<uint32_t, uint32_t> by_body;     // body handle -> index
    std::vector<dai_transform> scratch;                 // as last drawn, the first `drawn`
    uint32_t drawn = 0;
    std::vector<dai_entity> drawn_entities;             // whose each instance is, as last drawn
    // Slots of removed entities, reused by the next attach. Without this an
    // editor session that rebuilds a body on every drag frame grows this
    // vector without bound. Entity ids are therefore NOT unique over time -
    // only the scene document's node ids are.
    std::vector<uint32_t> free_slots;
};
