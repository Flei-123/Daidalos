#include "cad.hpp"

#include "brep/recover.hpp"
#include "export/export.hpp"
#include "features.hpp"

namespace daicad {
namespace {

const double DEFAULT_TOLERANCE = 0.02;      /* mm, of the working mesh and of STL */
const double FINEST = 0.001, COARSEST = 1;

struct Material { const char *name; double density; };
const Material MATERIALS[] = { { "steel", 7.85 },   { "stainless", 8.0 }, { "aluminium", 2.70 }, { "brass", 8.5 },
                               { "copper", 8.96 },  { "titanium", 4.51 }, { "pla", 1.24 },       { "petg", 1.27 },
                               { "abs", 1.04 },     { "pa12", 1.01 } };

bool density_of(Recipe &recipe, const Value *root, double *out) {
    if (root->get("density")) {
        *out = recipe.required(root, "density", "part");
        return recipe.ok() && (*out > 0 || recipe.fail("density", "must be above 0"));
    }
    const Value *material = root->get("material");
    if (!material) return true;
    for (const Material &m : MATERIALS)
        if (material->type == Value::STRING && material->str == m.name) { *out = m.density; return true; }
    std::string known;
    for (const Material &m : MATERIALS) known += std::string(known.empty() ? "" : ", ") + m.name;
    return recipe.fail("material", "one of " + known + ", or give \"density\"");
}

}  // namespace

bool build_part(const std::string &json, const std::map<std::string, double> &overrides, Part &out,
                std::string *error) {
    daijson::Document document;
    if (!document.parse(json.data(), json.size(), error)) return false;
    const Value *root = document.root();
    if (!root || root->type != Value::OBJECT) { *error = "a part recipe is a JSON object"; return false; }
    Recipe recipe(root->get("params"), overrides);
    SurfaceTable table;
    const double tolerance = recipe.number(root, "tolerance", DEFAULT_TOLERANCE, "part");
    if (tolerance < FINEST || tolerance > COARSEST) recipe.fail("tolerance", "0.001 to 1 mm");
    FeatureRun run{ recipe, { table, tolerance }, {}, {} };
    out = Part{};
    if (!recipe.ok() || !recipe.resolve_all() || !density_of(recipe, root, &out.density) ||
        !apply_features(run, root->get("features"), "features")) {
        *error = recipe.error();
        return false;
    }
    if (!recover(run.part, table, out.brep, out.mesh, error)) return false;
    out.measures = measure(out.brep.surfaces, out.brep.faces, out.mesh);
    const Value *name = root->get("name");
    out.name = name && *name->string() ? name->string() : "part";
    out.parameters = recipe.values();
    for (const SketchNote &s : run.sketches) out.sketches.push_back({ s.where, s.freedom });
    return true;
}

bool save_part(const Part &part, const std::string &path, std::string *error) {
    const size_t dot = path.rfind('.');
    std::string kind = dot == std::string::npos ? "" : path.substr(dot + 1);
    for (char &c : kind) c = (char)std::tolower((unsigned char)c);
    if (kind == "step" || kind == "stp") return write_step(part, path, error);
    if (kind == "stl") return write_stl(part, path, error);
    if (kind == "glb") return write_part_glb(part, path, LIFE_SIZE, error);
    *error = "save as .step, .stl or .glb: " + path;
    return false;
}

}  // namespace daicad
