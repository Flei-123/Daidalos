// One surface of a person on its way from the published pose to a mesh of the model.
#ifndef DAI_HUMAN_SHEET_HPP
#define DAI_HUMAN_SHEET_HPP

#include "body.hpp"
#include "garment.hpp"

namespace daihuman {

struct Sheet {
    std::vector<V3>     points;            /* published pose */
    std::vector<Anchor> anchors;           /* what holds each point */
    std::vector<Grip>   grips;             /* and the bones that move it */
    std::vector<Quad>   quads;
    std::vector<Uv>     uvs;
    size_t              budget = 0;        /* triangles per side, 0 = all */
    bool                stiff = false;     /* a shoe keeps its shape, cloth gives way */
    bool                opaque = true;     /* lace shows what lies under it */
    std::vector<bool>   buried;            /* per point: under an opaque layer, empty = none is */
    double              sight = 0.05;      /* metres one can look in at what lies buried */
};

/* The body itself, or any group of the published mesh. */
Sheet sheet_of(const Body &body, const std::string &group);
Sheet sheet_of(const Body &body, const Garment &garment);

/* Leaves out what lies under something that covers it. */
void hide(const std::vector<bool> &covered, Sheet *sheet);

/* The edges that only one quad has: hems, collars, the outline of a beard. */
std::vector<std::pair<uint16_t, uint16_t>> open_edges(const std::vector<Quad> &quads);

/* Points along them. */
std::vector<V3> open_ends(const std::vector<V3> &points, const std::vector<Quad> &quads);

/* Per point, as the quads lie. */
std::vector<V3> normals_of(const std::vector<V3> &points, const std::vector<Quad> &quads);

/* The bare triangles, for rays. */
daimodel::TriMesh solid(const Sheet &sheet);

/* Into the rest pose, with normals, weights and, where the face moves it, morphs. */
daimodel::TriMesh to_mesh(const Body &body, const Sheet &sheet);

} // namespace daihuman

#endif
