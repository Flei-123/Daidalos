// Setting a structure up and hitting it. The falling is in collapse.cpp.
#include "breakable.hpp"

#include "contact.hpp"
#include "debris.hpp"

#include "../game_state.hpp"

#include "dai_vecmath.hpp"

#include <algorithm>
#include <cmath>

using namespace daimath;

namespace daigame {
namespace {

const float CRUSH_SHARE = 0.45f;   // of a blow's radius: nothing of a piece survives there
const size_t BLAST_CHUNK = 12;

daidestruct::Piece shape_of(dai_node node, const dai_node_desc &r) {
    daidestruct::Piece p;
    dai_vec3 scale{ 1, 1, 1 };
    dai_doc_world_transform(state().doc, node, &p.center, &p.turn, &scale);
    p.center = sum(p.center, rotate(p.turn, mul(r.collider_center, scale)));
    const dai_vec3 half = mul(r.half_extent, scale);
    p.half = { std::fabs(half.x), std::fabs(half.y), std::fabs(half.z) };
    return p;
}

dai_body standing_collider(const daidestruct::Piece &p, dai_node node) {
    dai_body_desc d{};
    d.shape = DAI_SHAPE_BOX;
    d.motion = DAI_STATIC;
    d.half_extent = p.half;
    d.position = p.center;
    d.rotation = p.turn;
    d.user_data = (uint32_t)node;
    return dai_body_create(state().world, &d);
}

}  // namespace

int make_breakable(dai_node root, float reserve, float span, dai_node dust) {
    State &g = state();
    std::vector<dai_node> children(dai_doc_children(g.doc, root, nullptr, 0));
    if (!children.empty()) dai_doc_children(g.doc, root, children.data(), (uint32_t)children.size());

    Structure s;
    s.dust = dust;
    std::vector<daidestruct::Piece> shapes;
    for (dai_node child : children) {
        const dai_node_desc *record = dai_doc_peek(g.doc, child);
        const dai_entity entity = record ? dai_doc_sync_entity(g.sync, child) : DAI_INVALID_ENTITY;
        if (entity == DAI_INVALID_ENTITY) continue;
        // A node with a body of its own cannot ride on a chunk.
        if (dai_scene_body(g.scene, entity) != DAI_INVALID_BODY) {
            log("kit.breakable: '%s' has physics of its own, switch its rigidbody off to make it a piece",
                record->name);
            continue;
        }
        shapes.push_back(shape_of(child, *record));
        const bool plain = record->shape == DAI_SHAPE_BOX && !record->asset[0] && !dai_scene_part_count(g.scene, entity);
        s.pieces.push_back({ child, entity, standing_collider(shapes.back(), child), -1, plain });
    }
    daidestruct::Rules rules;
    if (reserve > 0) rules.reserve = reserve;
    if (span > 0) rules.span = span;
    s.frame.build(std::move(shapes), rules);
    const int count = (int)s.pieces.size();
    if (count) g.run.destruction.structures.push_back(std::move(s));
    return count;
}

int hit_breakables(dai_vec3 at, float radius, float speed) {
    DestructionRun &run = state().run.destruction;
    int struck = 0;
    for (size_t index = 0; index < run.structures.size(); ++index) {
        Structure &s = run.structures[index];
        std::vector<uint32_t> thrown;
        for (uint32_t i = 0; i < s.frame.size(); ++i) {
            if (!s.frame.alive(i)) continue;
            const float distance = length(difference(s.frame.piece(i).center, at));
            if (distance > radius) continue;
            ++struck;
            s.disturbed = true;
            if (distance < radius * CRUSH_SHARE) crumble(s, i);
            else thrown.push_back(i);
        }
        for (std::vector<uint32_t> &cluster : s.frame.clusters(thrown, BLAST_CHUNK)) {
            FallingPieces falling;
            falling.structure = (int)index;
            falling.pieces = std::move(cluster);
            falling.away_from = at;
            falling.thrown = speed;
            release(s, std::move(falling));
        }
    }
    return struck;
}

}  // namespace daigame
