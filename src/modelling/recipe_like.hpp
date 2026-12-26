// "like": a recipe or a part that says only what is different from another one.
#ifndef DAI_MODELLING_RECIPE_LIKE_HPP
#define DAI_MODELLING_RECIPE_LIKE_HPP

#include "json_read.hpp"

#include <memory>
#include <vector>

namespace daimodel {

/* Keeps the files and the merged values alive that a recipe points into. */
struct RecipeSources {
    std::vector<std::unique_ptr<daijson::Document>> files;
    std::vector<std::unique_ptr<Json>>              merged;
};

/* A recipe's "like" names a file beside it. Materials, parts and joints are
 * matched by name: a material is replaced, a part, joint or growth takes over what it
 * does not say itself, new ones are added behind; "without" names the parts it
 * does not want. `*root` then points to the complete recipe. */
bool complete_recipe(const Json **root, const std::string &base_dir, RecipeSources &keep, std::string *err);

/* A part's "like" names an earlier part. */
bool complete_part(const Json &parts, size_t index, Json &out, std::string *err);

} // namespace daimodel

#endif
