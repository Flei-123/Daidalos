// Where a node stands, applied to what belongs to it.
#ifndef DAI_AGENT_CHECK_PLACEMENT_HPP
#define DAI_AGENT_CHECK_PLACEMENT_HPP

#include "world.hpp"

#include "dai_doc.h"

namespace daicheck {

struct Placement {
    dai_vec3 position{};
    dai_quat rotation{ 0, 0, 0, 1 };
    dai_vec3 scale{ 1, 1, 1 };

    V3 turned(const V3 &v) const;
    V3 applied(const V3 &local) const;
    TriMesh applied(const TriMesh &mesh) const;
    Writing applied(const Writing &w) const;
    Collider collider(const dai_compound_part &part, const dai_vec3 &centre) const;
};

// Where the running game has the node right now.
Placement placement_of(dai_node node);

// A box, ball or barrel as the renderer draws a node without a model.
TriMesh shape_mesh(int shape, const dai_vec3 &half);

// The vertices of a figure in the pose it is drawn in, one group per joint.
std::vector<Limb> posed_limbs(dai_node node, const ModelFile &file, const Placement &at);

}  // namespace daicheck

#endif
