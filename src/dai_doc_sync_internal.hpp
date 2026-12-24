// The running world's side of a document, shared by the files that reconcile
// the two. Not part of any public API.
#pragma once

#include "dai_doc.h"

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

}  // namespace daisync

struct dai_doc_sync {
    dai_doc   *doc = nullptr;
    dai_scene *scene = nullptr;
    dai_world *world = nullptr;
    dai_asset_resolve_fn resolve_asset = nullptr;
    void                *resolve_user = nullptr;
    std::unordered_map<dai_node, daisync::Live> live;
    std::unordered_map<dai_entity, dai_node> by_entity;
    std::unordered_map<dai_body, dai_node>   by_body;
    bool zero_velocities = false;
};

namespace daisync {

// Builds, rebuilds and removes the vehicles of the document's chassis nodes and
// binds their wheel nodes. `fresh` also throws away what a vehicle was doing.
void sync_vehicles(dai_doc_sync *s, bool fresh);

}  // namespace daisync
