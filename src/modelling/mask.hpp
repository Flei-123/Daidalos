// Where on a body a layer belongs: by slope, height, noise, a region, near lines
// drawn on it, where its shape wears or gets wet, or in the pieces of a picture.
#ifndef DAI_MODELLING_MASK_HPP
#define DAI_MODELLING_MASK_HPP

#include "form.hpp"
#include "path.hpp"
#include "texture.hpp"

namespace daimodel {

/* Lines on the surface: panel gaps, seams, veins. */
struct Strokes {
    struct Line {
        std::vector<V3> points;
        V3 lo, hi;                        /* its bounds, to skip it quickly */
    };
    std::vector<Line> lines;
    double width = 0.01, soft = 0.005;    /* metres at full strength, and to fade out at each side */
    int    axis = -1;                     /* drawn onto the body from this direction, -1 = lines in space */
    bool   mirror = false;
};

/* Paint does not fade, it comes off in pieces. The other conditions say how much
 * is gone at a place, a picture says which pieces go first: the dark ones. */
struct Pieces {
    std::shared_ptr<const Texture> texture;   /* none = the conditions fade as they are */
    Projection projection;
    double     share = 1;                 /* where the other conditions are all met, what is darker than this is gone */
    double     soft = 0.03;               /* of the picture's brightness, half the width of an edge */
};

/* Where the shape lets rust, dirt or water sit. The sources add up. */
struct Worn {
    struct Source { double reach = 0, amount = 0; };   /* metres until it is gone, 0..1 right there */
    bool     on = false;
    Source   joints, edges, foot;
    double   runs = 0;                    /* 0..1, how strong the trails are */
    RunStyle style;
    double   everywhere = 0;
    Luck     luck;
};

struct Mask {
    bool     up = false, height = false, noise = false, within = false;
    double   up_lo = 0, up_hi = 1;        /* normal.y range         */
    double   y_lo = 0, y_hi = 1;          /* object space height    */
    double   noise_lo = 0, noise_hi = 1, noise_scale = 1;
    uint32_t seed = 1;
    V3       box_lo, box_hi;              /* the region of "within" */
    double   box_soft = 0;
    Strokes  strokes;
    Worn     worn;
    Pieces   pieces;
};

bool read_mask(const Json *j, const Skeleton &skeleton, TextureCache &textures, Mask &m, std::string *err);

/* `texel`: metres one pixel of the map being baked covers, 0 where nothing is baked. `place`: what
 * the shape does there; without it nothing is worn. */
double mask_weight(const Mask &m, V3 p, V3 normal, double texel = 0, const Place *place = nullptr);

/* "x", "y", "z" as 0, 1, 2; anything else is -1. */
int axis_of(const std::string &name);

} // namespace daimodel

#endif
