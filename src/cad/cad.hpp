// The CAD kernel's front door: a part recipe (JSON) in, an exact solid out, and
// the files it can be written to. Recipes: docs/CAD.md.
#ifndef DAI_CAD_HPP
#define DAI_CAD_HPP

#include "brep/brep.hpp"
#include "brep/measure.hpp"

#include <map>
#include <string>
#include <vector>

namespace daicad {

struct Part {
    std::string name;
    Brep        brep;
    FaceMesh    mesh;
    Measures    measures;
    double      density = 0;                        /* g/cm^3, 0 = unknown */
    std::map<std::string, double> parameters;       /* as they resolved */
    std::vector<std::pair<std::string, int>> sketches;  /* constrained ones and how far they can still move */

    double grams() const { return measures.volume / 1000 * density; }
};

/* `overrides` replace values of the recipe's "params". */
bool build_part(const std::string &recipe_json, const std::map<std::string, double> &overrides, Part &out,
                std::string *error);

/* By the path's extension: .step or .stp, .stl, .glb. */
bool save_part(const Part &part, const std::string &path, std::string *error);

}  // namespace daicad

#endif
