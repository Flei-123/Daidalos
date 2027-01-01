// "human" in a model recipe: from its words to a dressed, rigged figure in parts the
// rest of the modelling pipeline treats like its own.
#ifndef DAI_HUMAN_FIGURE_HPP
#define DAI_HUMAN_FIGURE_HPP

#include "../modelling/asset.hpp"

namespace daihuman {

struct FigurePart {
    std::string         name;              /* "body", "hair", "overall": also the material's name, body wears "skin" */
    daimodel::Material  material;
    daimodel::TriMesh   mesh;
    bool                shades = true;     /* hair would blacken what it lies on */
};

struct Figure {
    daimodel::Skeleton      skeleton;
    std::vector<FigurePart> parts;
    daimodel::Origin        origin;
    unsigned                seed = 0;    /* of this person: their way to stand */
};

/* Downloads what the cache lacks. */
bool make_figure(const daimodel::Json &human, Figure &out, std::string *err);

/* Puts the figure into a recipe whose own materials are read already. One of those
 * that is named like a part's lends it its layers: mud on "skin", rust on "boots". */
void join(Figure &figure, const daimodel::Json *materials, daimodel::Recipe &out);

} // namespace daihuman

#endif
