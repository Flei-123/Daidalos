// The feature list of a recipe, applied in order. A new feature type is one row in
// the table of features.cpp.
#ifndef DAI_CAD_FEATURES_HPP
#define DAI_CAD_FEATURES_HPP

#include "recipe.hpp"
#include "solid/build.hpp"

namespace daicad {

struct SketchNote {
    std::string where;
    int freedom;                /* ways the constrained sketch can still move */
};

struct FeatureRun {
    Recipe &recipe;
    Build   build;
    Body    part;
    std::vector<SketchNote> sketches;
};

bool apply_features(FeatureRun &run, const Value *features, const std::string &where);

}  // namespace daicad

#endif
