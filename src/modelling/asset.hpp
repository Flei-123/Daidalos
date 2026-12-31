// What the pipeline passes from stage to stage: parsed recipe, pieces in the
// making, finished surfaces.
#ifndef DAI_MODELLING_ASSET_HPP
#define DAI_MODELLING_ASSET_HPP

#include "layers.hpp"
#include "bake.hpp"
#include "check.hpp"
#include "clips.hpp"
#include "growth.hpp"
#include "recipe_like.hpp"

#include <map>
#include <string>
#include <vector>

namespace daimodel {

/* When a coarser version takes over, and how coarse it is. */
struct LevelStep {
    double ratio = 1;     /* of the full triangle count */
    double screen = 0;    /* once the model covers less than this of the view height */
};

struct Piece;

/* Where the parts of a person came from, and what was decided for the recipe. */
struct Origin {
    std::vector<std::string> archives;     /* names in src/human/archive.cpp */
    std::vector<std::string> notes;
};

struct Recipe {
    std::string                     name = "model";
    std::string                     folder;              /* where relative paths start */
    Skeleton                        skeleton;
    std::map<std::string, Material> materials;
    std::vector<Clip>               clips;
    Growths                         growths;             /* branches that parts name */
    std::shared_ptr<RecipeSources>  sources;             /* what `parts` may point into */
    const Json                     *parts = nullptr;
    std::shared_ptr<std::vector<Piece>> people;          /* what "human" gave, built before the parts */
    Origin                          origin;
    int                             texture_size = 1024;
    int                             ao_rays = 16;
    std::vector<LevelStep>          lods;
    double                          scale = 1, raise = 0; /* of the finished model; raised first */
};

const int kEveryLevel = 99;

/* One shape of one part, with its material. */
struct Piece {
    std::string      part;
    const Material  *material = nullptr;
    TriMesh          high, low;   /* already skinned if bound rigidly      */
    std::vector<int> bind;        /* joints that may move it, empty = all */
    std::vector<std::string> follow;   /* earlier parts whose skin it sticks to */
    double           reach = 0.1;
    int              soften = 6;  /* rounds of evening out its skin weights */
    bool             fur = false;
    bool             shades = true; /* darkens what lies next to it in the bind pose */
    int              first_level = 0, last_level = kEveryLevel;   /* of detail it is drawn in */

    /* Drawn as it is in the levels it names, instead of being thinned out for the coarser ones. */
    bool authored() const { return first_level > 0 || last_level < kEveryLevel; }
    bool in_level(int level) const { return level >= first_level && level <= last_level; }
};

/* One draw call of the finished model. */
struct Surface {
    std::string name;
    TriMesh     mesh;
    Maps        maps;             /* empty size = no textures */
    double      roughness = 1, metallic = 1;
    V3          emissive = v3(0, 0, 0);
    double      transparency = 0;
    double      thickness = 0, refraction = 1.5;   /* glass, see Material */
    double      translucency = 0;
    double      charred = 0, embers = 0;   /* above 0: the ORM map's alpha is how far it is burnt */
    double      cutoff = 0;       /* above 0: the base map has holes */
    Nature      nature = Nature::PLAIN;
    double      moisture = 0;
};

/* The model again with fewer triangles; textures come from the full one. */
struct Level {
    LevelStep            step;
    std::vector<Surface> surfaces;    /* same order as Model::surfaces */
};

struct PartReport {
    std::string name;
    bool        worn = false;      /* open cloth, hair, skin: no closed body, nothing to mend */
    size_t      high_triangles = 0;
    CheckReport check;
};

struct Model {
    std::vector<Through>              through;          /* parts breaking through thin parts */
    int                               shared_planes = 0; /* flickering part pairs, settled   */
    std::string                       name;
    Skeleton                          skeleton;
    std::vector<Clip>                 clips;
    std::vector<Surface>              surfaces;
    std::vector<Level>                lods;    /* finest first */
    std::vector<PartReport>           parts;
    Origin                            origin;
};

/* `base_dir` is where relative paths in the recipe start. */
bool read_recipe(const Json &root, const std::string &base_dir, Recipe &out, std::string *err);

/* Runs every part's shapes, transforms, instancing and triangle budgets. */
bool build_pieces(const Recipe &recipe, std::vector<Piece> &out, std::string *err);

/* Skinning, atlas, baking and LODs: pieces become surfaces. */
bool assemble(const Recipe &recipe, std::vector<Piece> &pieces, Model &out, std::string *err);

bool build_model(const Json &root, const std::string &base_dir, Model &out, std::string *err);
bool export_model(const Model &model, const std::string &path, std::string *err);
std::string report_json(const Model &model);

} // namespace daimodel

#endif
