// The one triangle mesh every modelling stage passes on: generators fill it,
// simplify/unwrap/bake/check/export read it. Built on daiblock's vector type so
// blockout solids and organic surfaces speak the same arithmetic.
#ifndef DAI_MODELLING_MESH_HPP
#define DAI_MODELLING_MESH_HPP

#include "dai_blockout.h"

#include <array>
#include <cstdint>
#include <vector>

namespace daimodel {

using daiblock::V3;
using daiblock::add;
using daiblock::cross;
using daiblock::dot;
using daiblock::length;
using daiblock::lerp;
using daiblock::mul;
using daiblock::normalise;
using daiblock::sub;
using daiblock::v3;

using Uv = std::array<float, 2>;

/* Up to four bones per vertex, the limit of dai_vertex and of glTF JOINTS_0.
 * All weights zero means "not skinned". */
struct Weights {
    std::array<uint8_t, 4> joint{ { 0, 0, 0, 0 } };
    std::array<float, 4>   weight{ { 0, 0, 0, 0 } };
};

struct TriMesh {
    std::vector<V3>       pos;
    std::vector<V3>       nrm;    /* empty or one per position */
    std::vector<Uv>       uv;     /* empty or one per position */
    std::vector<Weights>  skin;   /* empty or one per position */
    std::vector<uint32_t> idx;

    size_t triangle_count() const { return idx.size() / 3; }
    bool   empty() const { return idx.empty(); }
};

/* Appends `src`; attributes missing on one side are filled with defaults. */
void append(TriMesh &dst, const TriMesh &src);

/* Scale, then rotate by XYZ euler degrees, then move. A mirroring scale flips
 * the winding so faces keep pointing outward. */
void transform(TriMesh &m, V3 move, V3 rotate_deg, V3 scale);

V3 rotate_euler(V3 p, V3 deg);

/* Merges vertices closer than `tolerance` and drops collapsed triangles. UVs
 * and normals are discarded: the caller recomputes what it needs. */
TriMesh weld(const TriMesh &m, double tolerance);

/* One id per distinct position: seams split vertices, topology must not care. */
std::vector<uint32_t> point_ids(const TriMesh &m);

/* Area weighted normals; faces that meet at more than `crease_deg` get their
 * own vertex, which keeps hard edges hard. */
void compute_normals(TriMesh &m, double crease_deg);

TriMesh from_solid(const daiblock::Solid &solid);

V3 face_normal(const TriMesh &m, size_t triangle);  /* length = 2 * area */

void bounds(const TriMesh &m, V3 *lo, V3 *hi);

/* FNV-1a over positions, attributes and indices: the determinism proof. */
uint64_t digest(const TriMesh &m);

} // namespace daimodel

#endif
