// What rides on the moving body above it: body-less nodes follow in the scene,
// parts whose own body physics never moves are put there every tick.

#include "dai_doc_sync_internal.hpp"

namespace daisync {
namespace {

using SyncedNode = std::pair<const dai_node, Live>;

// The nearest ancestor whose body physics can move.
const SyncedNode *moving_ancestor(const dai_doc_sync *s, dai_node parent) {
    while (parent != DAI_INVALID_NODE) {
        auto it = s->live.find(parent);
        if (it != s->live.end() && it->second.body != DAI_INVALID_BODY &&
            !is_fixed(it->second.built)) return &*it;
        const dai_node_desc *r = dai_doc_peek(s->doc, parent);
        if (!r) break;
        parent = r->parent;
    }
    return nullptr;
}

bool has_fixed_part(const dai_doc_sync *s, dai_node n) {
    std::vector<dai_node> children(dai_doc_children(s->doc, n, nullptr, 0));
    if (!children.empty()) dai_doc_children(s->doc, n, children.data(), (uint32_t)children.size());
    for (dai_node child : children) {
        const dai_node_desc *record = dai_doc_peek(s->doc, child);
        if (!record) continue;
        const dai_node_desc &r = *record;
        if ((is_fixed(r) && !r.no_body) || has_fixed_part(s, child)) return true;
    }
    return false;
}

void follow(dai_doc_sync *s, dai_node n, const Live &part) {
    const SyncedNode *carrier = moving_ancestor(s, part.built.parent);
    const bool has_body = part.body != DAI_INVALID_BODY;
    if (!carrier) {
        if (!has_body) dai_scene_follow_body(s->scene, part.entity, DAI_INVALID_BODY, {}, { 0, 0, 0, 1 });
        return;
    }
    if (has_body && !is_fixed(part.built)) return;
    const BodyFrame frame = body_frame(s, carrier->first, carrier->second.built);
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(s->doc, n, &position, &rotation, &scale);
    const dai_quat local = daimath::qmul(frame.inverse, rotation);
    if (has_body)       // a part's body sits at its collider, not at the node
        s->parts.push_back({ part.body, carrier->second.body,
                             frame.local(body_frame(s, n, part.built).origin), local });
    else
        dai_scene_follow_body(s->scene, part.entity, carrier->second.body, frame.local(position), local);
}

}  // namespace

// The moving node at the top of the assembly `n` belongs to, and `n` itself
// when it is that node and carries solid parts. Members never collide.
uint32_t collision_group(const dai_doc_sync *s, dai_node n, const dai_node_desc &r) {
    const SyncedNode *top = nullptr;
    for (const SyncedNode *a = moving_ancestor(s, r.parent); a; a = moving_ancestor(s, a->second.built.parent)) top = a;
    if (top) return is_fixed(r) ? top->first : 0;
    return !is_fixed(r) && has_fixed_part(s, n) ? n : 0;
}

// Measured between authored poses, so it does not matter how far a body has
// already moved.
void sync_followers(dai_doc_sync *s) {
    s->parts.clear();
    for (const auto &kv : s->live)
        if (kv.second.entity != DAI_INVALID_ENTITY) follow(s, kv.first, kv.second);
}

}  // namespace daisync

void dai_doc_sync_move_parts(dai_doc_sync *s) {
    if (!s) return;
    for (const daisync::Part &p : s->parts) {
        dai_transform carrier{};
        if (dai_body_get(s->world, p.carrier, &carrier) != DAI_OK) continue;
        const dai_vec3 offset = daimath::rotate(carrier.rotation, p.position);
        dai_body_set_transform(s->world, p.body,
                               { carrier.position.x + offset.x, carrier.position.y + offset.y,
                                 carrier.position.z + offset.z },
                               daimath::qmul(carrier.rotation, p.rotation));
    }
}
