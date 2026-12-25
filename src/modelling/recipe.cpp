#include "asset.hpp"

#include <algorithm>

namespace daimodel {

namespace {

const int kMinTexture = 64, kMaxTexture = 4096;

} // namespace

bool read_recipe(const Json &recipe, const std::string &base_dir, Recipe &out, std::string *err) {
    out.sources = std::make_shared<RecipeSources>();
    const Json *whole = &recipe;
    if (!complete_recipe(&whole, base_dir, *out.sources, err)) return false;
    const Json &root = *whole;
    if (root.type != Json::OBJECT) return fail(err, "a recipe is a JSON object");
    out.name = text(root, "name", "model");
    if (const Json *sk = root.get("skeleton"))
        if (!read_skeleton(*sk, out.skeleton, err)) return false;
    if (!read_materials(root.get("materials"), base_dir, out.skeleton, out.materials, err)) return false;
    if (!read_clips(root.get("clips"), out.skeleton, out.clips, err)) return false;
    out.parts = root.get("parts");
    if (!out.parts || !out.parts->size()) return fail(err, "the recipe has no parts");
    if (const Json *bake = root.get("bake")) {
        out.texture_size = integer(*bake, "size", out.texture_size);
        out.ao_rays = std::max(0, std::min(128, integer(*bake, "ao_rays", out.ao_rays)));
    }
    if (out.texture_size < kMinTexture || out.texture_size > kMaxTexture)
        return fail(err, "bake.size must be between 64 and 4096");
    const Json *lods = root.get("lods");
    for (size_t i = 0; lods && i < lods->size(); ++i) {
        const double ratio = lods->at(i)->num();
        if (ratio <= 0 || ratio >= 1) return fail(err, "lods are triangle ratios between 0 and 1");
        if (i > 0 && ratio >= out.lod_ratios.back()) return fail(err, "lods must get smaller from level to level");
        if (i + 1 >= DAI_MAX_LOD_LEVELS) return fail(err, "too many lods, the renderer holds three");
        out.lod_ratios.push_back(ratio);
    }
    return true;
}

bool build_model(const Json &root, const std::string &base_dir, Model &out, std::string *err) {
    Recipe recipe;
    if (!read_recipe(root, base_dir, recipe, err)) return false;
    std::vector<Piece> pieces;
    if (!build_pieces(recipe, pieces, err)) return false;
    out.name = recipe.name;
    out.skeleton = recipe.skeleton;
    out.clips = recipe.clips;
    return assemble(recipe, pieces, out, err);
}

} // namespace daimodel
