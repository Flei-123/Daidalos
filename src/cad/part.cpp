#include "cad.hpp"

#include "brep/recover.hpp"
#include "export/export.hpp"
#include "features.hpp"

#include <cstdio>

namespace daicad {
namespace {

const double DEFAULT_TOLERANCE = 0.02;      /* mm, of the working mesh and of STL */
const double FINEST = 0.001, COARSEST = 1;

struct Material { const char *name; double density; bool is_metal; };
const Material MATERIALS[] = {
    { "steel", 7.85, true },  { "stainless", 8.0, true },  { "aluminium", 2.70, true }, { "brass", 8.5, true },
    { "copper", 8.96, true }, { "titanium", 4.51, true },  { "pla", 1.24, false },      { "petg", 1.27, false },
    { "abs", 1.04, false },   { "pa12", 1.01, false },     { "ptfe", 2.2, false },      { "peek", 1.32, false },
    { "quartz", 2.2, false }, { "glass", 2.5, false },     { "acrylic", 1.19, false },  { "rubber", 1.2, false },
};

bool read_material(Recipe &recipe, const Value *root, Part &out) {
    const Value *name = root->get("material");
    const Material *found = nullptr;
    std::string known;
    for (const Material &m : MATERIALS) {
        if (name && name->type == Value::STRING && name->str == m.name) found = &m;
        known += std::string(known.empty() ? "" : ", ") + m.name;
    }
    if (found) {
        out.material = found->name;
        out.is_metal = found->is_metal;
        out.density = found->density;
    }
    if (root->get("density")) {
        out.density = recipe.required(root, "density", "part");
        return recipe.ok() && (out.density > 0 || recipe.fail("density", "must be above 0"));
    }
    return !name || found || recipe.fail("material", "one of " + known + ", or give \"density\"");
}

/* "color": "#rrggbb", "opacity": 0..1 */
bool read_look(Recipe &recipe, const Value *root, Look &out) {
    out.opacity = recipe.number(root, "opacity", 1, "part");
    if (out.opacity <= 0 || out.opacity > 1) return recipe.fail("opacity", "above 0, at most 1");
    const Value *color = root->get("color");
    out.given = color || out.opacity < 1;
    if (!color) return recipe.ok();
    unsigned rgb[3];
    int used = 0;
    if (color->type != Value::STRING || std::sscanf(color->str.c_str(), "#%2x%2x%2x%n", &rgb[0], &rgb[1], &rgb[2], &used) != 3 ||
        used != 7 || color->str.size() != 7)
        return recipe.fail("color", "\"#rrggbb\" is expected");
    for (int i = 0; i < 3; ++i) out.rgb[i] = rgb[i] / 255.0;
    return recipe.ok();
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
    if (!recipe.ok() || !recipe.resolve_all() || !read_material(recipe, root, out) ||
        !read_look(recipe, root, out.look) ||
        !apply_features(run, root->get("features"), "features")) {
        *error = recipe.error();
        return false;
    }
    if (!recover(run.part, table, out.brep, out.mesh, error)) return false;
    out.facets = run.part;
    out.measures = measure(out.brep.surfaces, out.brep.faces, out.mesh);
    const Value *name = root->get("name");
    out.name = name && *name->string() ? name->string() : "part";
    out.parameters = recipe.values();
    for (const SketchNote &s : run.sketches) out.sketches.push_back({ s.where, s.freedom });
    return true;
}

bool save_part(const Part &part, const std::string &path, std::string *error) {
    const std::string kind = file_kind(path);
    if (kind == "step" || kind == "stp") return write_step(part, path, error);
    if (kind == "stl") return write_stl(part, path, error);
    if (kind == "glb") return write_part_glb(part, path, LIFE_SIZE, error);
    *error = "save as .step, .stl or .glb: " + path;
    return false;
}

}  // namespace daicad
