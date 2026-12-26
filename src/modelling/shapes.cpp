#include "shapes.hpp"

namespace daimodel {

namespace {

struct ShapeEntry {
    const char  *type;
    ShapeBuilder build;
};

const ShapeEntry kShapes[] = {
    { "box", build_blockout },     { "cylinder", build_blockout }, { "stairs", build_blockout },
    { "arch", build_blockout },    { "wedge", build_blockout },    { "loft", build_loft },
    { "lathe", build_lathe },      { "sdf", build_sdf },           { "body", build_body },
    { "membrane", build_membrane }, { "scatter", build_scatter },     { "cushion", build_cushion },
    { "drape", build_drape },       { "plate", build_plate },           { "fur", build_fur },
    { "branches", build_branches },   { "text", build_text },
};

} // namespace

bool displaces_in_field(const std::string &type) { return type == "sdf" || type == "body"; }

bool build_shape(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    const std::string type = text(spec, "type");
    for (const ShapeEntry &e : kShapes)
        if (type == e.type) return e.build(spec, ctx, out, err);
    return fail(err, "unknown shape type \"" + type + "\"");
}

} // namespace daimodel
