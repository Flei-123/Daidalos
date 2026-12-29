// The human body as data: one mesh, thousands of shapes that push its vertices
// about, and which bone holds which vertex. Read once from the published text files
// (pack_build.cpp), afterwards from one binary file in the user's cache.
#ifndef DAI_HUMAN_PACK_HPP
#define DAI_HUMAN_PACK_HPP

#include "../modelling/mesh.hpp"

#include <map>
#include <string>
#include <vector>

namespace daihuman {

using daimodel::Uv;
using daimodel::V3;

using Bytes = std::vector<uint8_t>;

/* Sparse: only the vertices a shape moves, in the order of their numbers. */
struct Shape {
    std::string           name;        /* "nose/nose-base-up", "face/jawOpen" */
    float                 step = 0;    /* metres one unit of `move` stands for */
    std::vector<uint16_t> vertex;
    std::vector<int16_t>  move;        /* x y z per vertex */

    V3 at(size_t i) const { return daimodel::v3(move[i * 3] * step, move[i * 3 + 1] * step, move[i * 3 + 2] * step); }
};

struct Quad {
    std::array<uint16_t, 4> v;         /* a triangle repeats its last corner */
    std::array<uint16_t, 4> uv;
};

struct Hold { uint16_t vertex; float weight; };

struct Pack {
    std::vector<V3>                          points;   /* metres, Y up, looking along +Z */
    std::vector<Uv>                          uvs;      /* v runs down, as in glTF */
    std::map<std::string, std::vector<Quad>> groups;   /* "body", "helper-l-eye", "joint-l-knee", ... */
    std::map<std::string, std::vector<Hold>> bones;    /* the published 163 bones, see rig.cpp */
    std::vector<Shape>                       shapes;   /* sorted by name */

    const Shape *shape(const std::string &name) const;
};

Bytes write_pack(const Pack &pack);
bool read_pack(const Bytes &file, Pack *out);

} // namespace daihuman

#endif
