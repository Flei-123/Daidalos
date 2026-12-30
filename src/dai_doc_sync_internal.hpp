// The running world's side of a document, shared by the files that reconcile
// the two. Not part of any public API.
#pragma once

#include "dai_doc.h"
#include "dai_vecmath.hpp"

#include <unordered_map>
#include <vector>

namespace daisync {

struct Live {
    dai_entity    entity = DAI_INVALID_ENTITY;
    dai_body      body = DAI_INVALID_BODY;
    uint64_t      rev = 0;
    dai_node_desc built{};      // the record the body was created from
    // What the resolver answered when this entity was built. The SAME path can
    // answer differently later - an asset loads asynchronously, so the first
    // answer is usually "not yet". Keeping it is what lets apply() notice.
    std::vector<dai_render_part> res_parts;
    dai_vehicle      vehicle = DAI_INVALID_VEHICLE;   // of a chassis node
    dai_vehicle_desc vehicle_desc{};                  // what it was built from
};

// A solid body below a moving one, in the carrier body's frame.
struct Part {
    dai_body body, carrier;
    dai_vec3 position;
    dai_quat rotation;
};

}  // namespace daisync

struct dai_doc_sync {
    dai_doc   *doc = nullptr;
    dai_scene *scene = nullptr;
    dai_world *world = nullptr;
    dai_asset_resolve_fn resolve_asset = nullptr;
    void                *resolve_user = nullptr;
    dai_asset_hitbox_fn  hitbox = nullptr;
    void                *hitbox_user = nullptr;
    std::unordered_map<dai_node, daisync::Live> live;
    std::unordered_map<dai_entity, dai_node> by_entity;
    std::unordered_map<dai_body, dai_node>   by_body;
    std::vector<daisync::Part> parts;
    bool zero_velocities = false;
};

namespace daisync {

// A node's body in the document: what parts riding on it are measured from.
struct BodyFrame {
    dai_vec3 origin{};
    dai_quat inverse{ 0, 0, 0, 1 };

    dai_vec3 local(dai_vec3 world) const {
        return daimath::rotate(inverse, { world.x - origin.x, world.y - origin.y, world.z - origin.z });
    }
};

inline BodyFrame body_frame(const dai_doc_sync *s, dai_node n, const dai_node_desc &r) {
    dai_vec3 position{}, scale{ 1, 1, 1 };
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_doc_world_transform(s->doc, n, &position, &rotation, &scale);
    const dai_vec3 offset = daimath::rotate(rotation, daimath::mul(r.collider_center, scale));
    return { { position.x + offset.x, position.y + offset.y, position.z + offset.z }, daimath::conjugate(rotation) };
}

// Whether physics never moves the body of this node.
inline bool is_fixed(const dai_node_desc &r) {
    return r.motion == DAI_STATIC || r.no_rigidbody || (r.disabled_comps & DAI_COMP_RIGIDBODY);
}

uint32_t collision_group(const dai_doc_sync *s, dai_node n, const dai_node_desc &r);

// Lets body-less nodes and solid parts ride on the moving body above them.
void sync_followers(dai_doc_sync *s);

// Builds, rebuilds and removes the vehicles of the document's chassis nodes and
// binds their wheel nodes. `fresh` also throws away what a vehicle was doing.
void sync_vehicles(dai_doc_sync *s, bool fresh);

}  // namespace daisync
