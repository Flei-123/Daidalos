// What is worn, as published: a mesh whose every point hangs on a triangle of the
// body, so it fits whatever shape the body takes. Eyes, teeth, hair and shoes alike.
#ifndef DAI_HUMAN_GARMENT_HPP
#define DAI_HUMAN_GARMENT_HPP

#include "pack_build.hpp"

namespace daihuman {

struct Anchor {
    std::array<uint16_t, 3> point{ { 0, 0, 0 } };      /* of the body */
    std::array<float, 3>    share{ { 1, 0, 0 } };
    V3                      off = daimodel::v3(0, 0, 0);   /* in lengths of Garment::ruler */
};

/* Offsets grow with the body: the distance of two of its points over a fixed one. */
struct Ruler { uint16_t from = 0, to = 0; double length = 0; };

struct Look {                      /* the published material */
    std::string color, normal;     /* picture files inside the archive, "" = none */
    V3     tint = daimodel::v3(1, 1, 1);
    double roughness = -1, metallic = 0;
    bool   see_through = false;    /* its picture has holes */
    bool   both_sides = false;
    bool   knitted = false;        /* made here: the picture is drawn, see knit.hpp */
};

struct Garment {
    ObjMesh             mesh;
    std::vector<Anchor> anchors;           /* one per point of the mesh */
    Ruler               ruler[3];          /* x y z */
    std::vector<bool>   covers;            /* per point of the body: nothing below shows there */
    int                 depth = 50;        /* what lies further out is larger */
    Look                look;
};

/* `file` is the garment's .mhclo inside the archive, `points` how many the body has. */
bool read_garment(const Archive &archive, const std::string &file, size_t points, Garment *out, std::string *why);
bool read_look(const Archive &archive, const std::string &file, Look *out, std::string *why);

/* The garment's points around a shaped body. */
std::vector<V3> fit(const Garment &garment, const std::vector<V3> &body);

} // namespace daihuman

#endif
