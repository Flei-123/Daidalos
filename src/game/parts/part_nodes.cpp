// The nodes of a part in the running document: putting them in, remembering
// what changed, taking them out.
#include "parts.hpp"
#include "../game_state.hpp"

#include <cmath>
#include <cstring>

namespace daigame {
namespace {

const float MOVED = 1e-4f;

dai_quat conjugate(dai_quat q) { return { -q.x, -q.y, -q.z, q.w }; }

dai_quat multiply(dai_quat a, dai_quat b) {
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}

// Where a body has come to, written into the record as a place under its parent.
void take_live_place(dai_node node, dai_node_desc *r) {
    dai_vec3 now{}, at{}, size{ 1, 1, 1 }, parent_at{}, parent_size{ 1, 1, 1 };
    dai_quat turned{ 0, 0, 0, 1 }, facing{ 0, 0, 0, 1 }, parent_turn{ 0, 0, 0, 1 };
    dai_doc_world_transform(state().doc, node, &at, &facing, &size);
    if (!live_transform(node, &now, &turned)) return;
    const float moved = std::fabs(now.x - at.x) + std::fabs(now.y - at.y) + std::fabs(now.z - at.z) +
                        std::fabs(turned.x - facing.x) + std::fabs(turned.y - facing.y) +
                        std::fabs(turned.z - facing.z) + std::fabs(turned.w - facing.w);
    if (moved < MOVED) return;
    dai_doc_world_transform(state().doc, r->parent, &parent_at, &parent_turn, &parent_size);
    const dai_vec3 d = rotate(conjugate(parent_turn),
                              { now.x - parent_at.x, now.y - parent_at.y, now.z - parent_at.z });
    r->position = { d.x / parent_size.x, d.y / parent_size.y, d.z / parent_size.z };
    r->rotation = multiply(conjugate(parent_turn), turned);
}

dai_node world_id(const Part &part, dai_node in_file) { return part.first_id + in_file; }

}  // namespace

void attach_batch(Part *part, size_t most) {
    State &g = state();
    const PartMemory &memory = g.run.parts.memory[part->name];
    const dai_doc *source = part->source.doc.get();
    for (size_t n = 0; n < most && part->next < part->order.size(); ++n, ++part->next) {
        const dai_node from = part->order[part->next], id = world_id(*part, from);
        const dai_node_desc *record = dai_doc_peek(source, from);
        if (!record) continue;
        dai_node_desc r = *record;
        r.prefab[0] = 0;
        r.part[0] = 0;          // a part does not bring parts of its own
        r.parent = r.parent ? world_id(*part, r.parent) : part->anchor;
        part->pristine[id] = r;
        const auto kept = memory.changed.find(id);
        if (memory.removed.count(id)) continue;
        // a child of a removed node has no parent and is refused here
        dai_doc_add_at(g.doc, id, kept != memory.changed.end() ? &kept->second : &r);
    }
}

void capture_memory(const Part &part) {
    State &g = state();
    PartMemory &memory = g.run.parts.memory[part.name];
    for (const auto &[id, pristine] : part.pristine) {
        dai_node_desc r{};
        if (dai_doc_get(g.doc, id, &r) != DAI_OK) { memory.removed.insert(id); continue; }
        take_live_place(id, &r);
        if (std::memcmp(&r, &pristine, sizeof(r)) != 0) memory.changed[id] = r;
        else memory.changed.erase(id);
    }
}

// Whatever hangs under the anchor, what a behaviour made at run time too.
void remove_part_nodes(const Part &part) {
    State &g = state();
    for (dai_node n : all_nodes(g.doc)) {
        const dai_node_desc *record = dai_doc_peek(g.doc, n);
        if (record && record->parent == part.anchor) dai_doc_remove(g.doc, n);
    }
}

}  // namespace daigame
