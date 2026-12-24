// Body-less nodes ride on the nearest moving body above them, the way children
// of a moving node are expected to.

#include "dai_doc_sync_internal.hpp"

namespace daisync {
namespace {

using SyncedNode = std::pair<const dai_node, Live>;

// The nearest ancestor that has a body, if physics can move that body.
const SyncedNode *moving_ancestor(const dai_doc_sync *s, dai_node parent) {
    while (parent != DAI_INVALID_NODE) {
        auto it = s->live.find(parent);
        if (it != s->live.end() && it->second.body != DAI_INVALID_BODY)
            return it->second.built.motion == DAI_STATIC ? nullptr : &*it;
        dai_node_desc r{};
        if (dai_doc_get(s->doc, parent, &r) != DAI_OK) break;
        parent = r.parent;
    }
    return nullptr;
}

void follow(dai_doc_sync *s, dai_node n, const Live &part) {
    const SyncedNode *carrier = moving_ancestor(s, part.built.parent);
    if (!carrier) {
        dai_scene_follow_body(s->scene, part.entity, DAI_INVALID_BODY, {}, { 0, 0, 0, 1 });
        return;
    }
    const BodyFrame frame = body_frame(s, carrier->first, carrier->second.built);
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(s->doc, n, &position, &rotation, &scale);
    dai_scene_follow_body(s->scene, part.entity, carrier->second.body, frame.local(position),
                          daimath::qmul(frame.inverse, rotation));
}

}  // namespace

// Measured between authored poses, so it does not matter how far a body has
// already moved.
void sync_followers(dai_doc_sync *s) {
    for (const auto &kv : s->live)
        if (kv.second.body == DAI_INVALID_BODY && kv.second.entity != DAI_INVALID_ENTITY)
            follow(s, kv.first, kv.second);
}

}  // namespace daisync
