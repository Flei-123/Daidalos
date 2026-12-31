// Thin layers (cloth, plates, sheets) that lie on something, and whether that
// something comes through them. One rule for model.build and scene.check.
#ifndef DAI_MODELLING_LAYERS_HPP
#define DAI_MODELLING_LAYERS_HPP

#include "bvh.hpp"

#include <string>
#include <vector>

namespace daimodel {

struct NamedMesh {
    std::string name;
    TriMesh     mesh;
};

// One connected body (by shared positions, 0.1 mm), with the name of the mesh
// its first triangle came from.
std::vector<NamedMesh> split_bodies(const std::vector<NamedMesh> &parts);

// Parity of ray crossings, majority of three; open cloth gives no promise.
bool inside_mesh(const Bvh &body, V3 p);

struct Through {
    std::string part, layer;       /* `part` comes through `layer` */
    double      share = 0;         /* of the layer's outer face    */
    double      depth = 0;         /* metres                       */
    V3          lo, hi;            /* where                        */
};

// Thin for its size and wide enough: what broken_through asks about.
bool is_layer(const TriMesh &body);

// Null share unless `layer` is a thin cover lying on `other` and `other` just breaks
// through it: not for what only sits on it, stands through it far, or holds no cover.
Through broken_through(const NamedMesh &layer, const Bvh &other);

// Every pair of bodies of different parts, worst first, one entry per part pair.
std::vector<Through> parts_through(const std::vector<NamedMesh> &parts);

}  // namespace daimodel

#endif
