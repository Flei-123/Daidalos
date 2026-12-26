// One small closed element: needle, spike, leaf or card. `scatter` strews them
// along paths, `fur` grows them out of a surface.
#ifndef DAI_MODELLING_SCATTER_ELEMENT_HPP
#define DAI_MODELLING_SCATTER_ELEMENT_HPP

#include "json_read.hpp"
#include "mesh.hpp"

#include <string>
#include <vector>

namespace daimodel {

/* The part of a cutout's texture one of its pictures takes up. */
struct PictureCell { double u = 0, v = 0, size = 1; };

/* `count` pictures stand in rows, as many above each other as beside. */
PictureCell picture_cell(int index, int count);
int picture_at(double u, double v, int count);

/* What "picture" of a shape names, one or a list to choose from; the first if it says nothing. */
bool read_picture_choice(const Json &spec, int count, std::vector<PictureCell> &out, std::string *err);

struct Element {
    V3     base, dir, side;
    double length = 0.1, width = 0.02, shade = 0.5;
    int    sides = 3;
    double flatten = 1.0;   /* width across / width along the second axis */
    double bulge = 0.0;     /* 0: cone from the base | else widest at this fraction */
    int    rows = 1;        /* rings between base and tip: a leaf that bends needs a few */
    bool   card = false;    /* a kite that carries a cutout picture */
    double bend = 0, fold = 0;   /* radians: over its length | each half up from the midrib */
    PictureCell picture;    /* a card's */
};

/* Appends the element; its UV is (random shade, base to tip), a card's is its
 * place in the cutout picture. `w` may be null: not skinned. */
void emit(TriMesh &m, const Element &e, const Weights *w);

} // namespace daimodel

#endif
