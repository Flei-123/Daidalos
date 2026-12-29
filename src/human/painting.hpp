// The published pictures, changed to what a recipe asks for: skins mixed and toned,
// cloth and hair in another colour.
#ifndef DAI_HUMAN_PAINTING_HPP
#define DAI_HUMAN_PAINTING_HPP

#include "garment.hpp"
#include "outfit.hpp"

#include "../modelling/material.hpp"

namespace daihuman {

/* 8 bit RGBA, any size. */
struct Bitmap {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    bool empty() const { return rgba.empty(); }
};

bool read_bitmap(const Archive &archive, const std::string &file, Bitmap *out, std::string *why);

/* Adds `share` of another picture of the same size and layout. */
void mix_in(const Bitmap &from, double share, std::vector<float> *sum);
Bitmap from_sum(const std::vector<float> &sum, int width, int height);

void tone(const Tone &tone, Bitmap *skin);

/* Published irises glow like glass marbles: greyer, and red ones brown. */
void calm_iris(Bitmap *eye);

/* Another colour with the same folds and strands. Where a piece has a colour and
 * something white or black beside it (a shirt under dungarees), only the colour
 * changes. `mesh` says which pixels are worn at all. */
void recolour(V3 colour, bool everything, const ObjMesh &mesh, Bitmap *cloth);

/* Some pixel of the worn part is a hole. */
bool has_holes(const ObjMesh &mesh, const Bitmap &picture);

} // namespace daihuman

#endif
