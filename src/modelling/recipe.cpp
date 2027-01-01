#include "asset.hpp"
#include "levels.hpp"

#include "../human/figure.hpp"
#include "../human/posture.hpp"

#include <algorithm>

namespace daimodel {

namespace {

/* A person comes with 50,000 triangles, a crowd stands mostly far away. */
const LevelStep kPersonLevels[] = { { 0.5, 0.5 * kScreenPerRatio }, { 0.2, 0.2 * kScreenPerRatio } };

const int kMinTexture = 64, kMaxTexture = 4096;

/* A ratio alone says when it takes over as well (kScreenPerRatio). */
bool read_step(const Json &j, LevelStep &out) {
    const bool pair = j.type == Json::ARRAY && j.size() == 2;
    out.ratio = pair ? j.at(0)->num() : j.num();
    out.screen = pair ? j.at(1)->num() : out.ratio * kScreenPerRatio;
    return out.ratio > 0 && out.ratio < 1 && out.screen > 0;
}

} // namespace

bool read_recipe(const Json &recipe, const std::string &base_dir, Recipe &out, std::string *err) {
    out.sources = std::make_shared<RecipeSources>();
    out.folder = base_dir;
    const Json *whole = &recipe;
    if (!complete_recipe(&whole, base_dir, *out.sources, err)) return false;
    const Json &root = *whole;
    if (root.type != Json::OBJECT) return fail(err, "a recipe is a JSON object");
    out.name = text(root, "name", "model");
    const Json *human = root.get("human");
    daihuman::Figure figure;
    if (human && !daihuman::make_figure(*human, figure, err)) return false;
    out.skeleton = figure.skeleton;
    if (const Json *sk = root.get("skeleton"))
        if (!read_skeleton(*sk, out.skeleton, err)) return false;
    if (!read_materials(root.get("materials"), base_dir, out.skeleton, out.materials, err)) return false;
    if (human) daihuman::join(figure, root.get("materials"), out);
    if (!read_clips(root.get("clips"), out.skeleton, -number(root, "raise", 0), out.clips, err)) return false;
    if (human && !daihuman::add_standing(figure, -number(root, "raise", 0), out, err)) return false;
    if (!read_growths(root.get("growths"), out.growths, err)) return false;
    out.parts = root.get("parts");
    if (!human && (!out.parts || !out.parts->size())) return fail(err, "the recipe has no parts");
    if (const Json *bake = root.get("bake")) {
        out.texture_size = integer(*bake, "size", out.texture_size);
        out.ao_rays = std::max(0, std::min(128, integer(*bake, "ao_rays", out.ao_rays)));
    }
    if (out.texture_size < kMinTexture || out.texture_size > kMaxTexture)
        return fail(err, "bake.size must be between 64 and 4096");
    out.scale = number(root, "scale", 1);
    if (out.scale <= 0) return fail(err, "scale must be positive");
    out.raise = number(root, "raise", 0);
    const Json *lods = root.get("lods");
    if (human && !lods) out.lods.assign(std::begin(kPersonLevels), std::end(kPersonLevels));
    for (size_t i = 0; lods && i < lods->size(); ++i) {
        LevelStep step;
        if (!read_step(*lods->at(i), step)) return fail(err, "lods are triangle ratios between 0 and 1, or [ratio, share of the view height]");
        if (i > 0 && (step.ratio >= out.lods.back().ratio || step.screen >= out.lods.back().screen))
            return fail(err, "lods must get smaller from level to level");
        if (i + 1 >= DAI_MAX_LOD_LEVELS) return fail(err, "too many lods, the renderer holds three");
        out.lods.push_back(step);
    }
    return true;
}

namespace {

/* Last of all: textures, masks and budgets were read in the recipe's own metres. */
void place_model(Model &m, double raise, double scale) {
    const auto placed = [=](V3 p) { return mul(add(p, v3(0, raise, 0)), scale); };
    const auto grow = [&](std::vector<Surface> &surfaces) {
        for (Surface &s : surfaces)
            for (V3 &p : s.mesh.pos) p = placed(p);
    };
    grow(m.surfaces);
    for (Level &level : m.lods) grow(level.surfaces);
    for (Joint &j : m.skeleton.joints) { j.pos = placed(j.pos); j.radius *= scale; }
    for (Clip &c : m.clips) {
        c.speed_x *= scale;
        c.speed_z *= scale;
        for (Track &t : c.tracks) {
            if (t.rotation) continue;
            const double up = m.skeleton.joints[t.joint].parent < 0 ? raise : 0;    /* the others move from their parent */
            for (size_t i = 0; i < t.values.size(); ++i) t.values[i] = float((t.values[i] + (i % 3 == 1 ? up : 0)) * scale);
        }
    }
}

} // namespace

bool build_model(const Json &root, const std::string &base_dir, Model &out, std::string *err) {
    Recipe recipe;
    if (!read_recipe(root, base_dir, recipe, err)) return false;
    std::vector<Piece> pieces;
    if (!build_pieces(recipe, pieces, err)) return false;
    out.name = recipe.name;
    out.skeleton = recipe.skeleton;
    out.clips = recipe.clips;
    out.origin = recipe.origin;
    if (!assemble(recipe, pieces, out, err)) return false;
    place_model(out, recipe.raise, recipe.scale);
    return true;
}

} // namespace daimodel
