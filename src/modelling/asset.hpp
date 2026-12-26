// What the pipeline passes from stage to stage: parsed recipe, pieces in the
// making, finished surfaces.
#ifndef DAI_MODELLING_ASSET_HPP
#define DAI_MODELLING_ASSET_HPP

#include "bake.hpp"
#include "check.hpp"
#include "clips.hpp"
#include "recipe_like.hpp"

#include <map>
#include <string>
#include <vector>

namespace daimodel {

struct Recipe {
    std::string                     name = "model";
    Skeleton                        skeleton;
    std::map<std::string, Material> materials;
    std::vector<Clip>               clips;
    std::shared_ptr<RecipeSources>  sources;             /* what `parts` may point into */
    const Json                     *parts = nullptr;
    int                             texture_size = 1024;
    int                             ao_rays = 16;
    std::vector<double>             lod_ratios;
    double                          scale = 1, raise = 0; /* of the finished model; raised first */
};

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
};

/* One draw call of the finished model. */
struct Surface {
    std::string name;
    TriMesh     mesh;
    Maps        maps;             /* empty size = no textures */
    double      roughness = 1, metallic = 1;
    V3          emissive = v3(0, 0, 0);
    double      transparency = 0;
    double      translucency = 0;
    double      cutoff = 0;       /* above 0: the base map has holes */
};

/* The model again with fewer triangles; textures come from the full one. */
struct Level {
    double               ratio = 1;   /* of the full triangle count */
    std::vector<Surface> surfaces;    /* same order as Model::surfaces */
};

struct PartReport {
    std::string name;
    size_t      high_triangles = 0;
    CheckReport check;
};

struct Model {
    std::string                       name;
    Skeleton                          skeleton;
    std::vector<Clip>                 clips;
    std::vector<Surface>              surfaces;
    std::vector<Level>                lods;    /* finest first */
    std::vector<PartReport>           parts;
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
