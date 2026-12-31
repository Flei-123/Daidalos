// What a check looks at: the things of the running scene as they are seen, what
// one can bump into, and the findings the rules report.
#ifndef DAI_AGENT_CHECK_WORLD_HPP
#define DAI_AGENT_CHECK_WORLD_HPP

#include "solids.hpp"

#include "daidalos.h"

namespace daicheck {

// A flat face with writing on it, seen from the side `normal` points to.
struct Writing {
    V3 centre, u, v, normal;            // u and v reach from the centre to the edges
};

// One vertex group of a posed figure.
struct Limb {
    std::string joint;
    std::vector<V3> points;
};

struct Thing {
    std::string name, asset, materials;
    dai_vec3 box{};                     // edges in metres of one drawn without a model, 0 = something else
    std::vector<std::unique_ptr<Solid>> solids;
    std::vector<Writing> writing;
    std::vector<Limb> limbs;            // only figures; they have no solids
    bool has_body = false;              // the node itself can be bumped into
    Bounds bounds, body_bounds;         // what is seen; what is bumped into
};

// A shape one bumps into: a box, or a round thing about its own y axis.
struct Collider {
    dai_vec3 centre{}, half{};
    dai_quat rotation{ 0, 0, 0, 1 };
    int shape = DAI_SHAPE_BOX;
};

struct World {
    std::string project;
    std::vector<Thing> things;
    std::vector<Collider> colliders;
    std::vector<V3> walkable;           // feet positions of the walkable ground
    std::vector<std::string> notes;     // what could not be looked at
};

struct Finding {
    std::string kind, node, other, message;
    Bounds place;
    double depth = 0, score = 0;
    V3 toward;                          // unit: where the picture is taken from
    int count = 1;                      // equal findings folded into this one
    std::string picture;
};

}  // namespace daicheck

#endif
