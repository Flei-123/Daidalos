#include "sketch.hpp"

#include "chain.hpp"
#include "constraints.hpp"
#include "shapes.hpp"

namespace daicad {
namespace {

struct NamedPlane { const char *name; V3 x, y, normal; };

/* XZ looks from the front, as drawings do: x to the right, y up, normal towards -Y. */
const NamedPlane PLANES[] = {
    { "XY", { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } },
    { "XZ", { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } },
    { "YZ", { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 0 } },
};

bool free_plane(Recipe &recipe, const Value *plane, const std::string &where, Frame &out) {
    out.origin = recipe.point3(plane, "origin", v3(0, 0, 0), where);
    const V3 normal = recipe.point3(plane, "normal", v3(0, 0, 1), where);
    const V3 x = recipe.point3(plane, "x", reference_direction(normal), where);
    if (length(normal) < 1e-9 || length(cross(normal, x)) < 1e-9)
        return recipe.fail(where, "\"normal\" and \"x\" must be two different directions");
    out.normal = normalise(normal);
    out.x = normalise(sub(x, mul(out.normal, dot(x, out.normal))));
    out.y = cross(out.normal, out.x);
    return recipe.ok();
}

bool is_constrained(const Value *sketch) {
    return sketch->get("lines") || sketch->get("arcs") || sketch->get("circles");
}

}  // namespace

bool read_frame(Recipe &recipe, const Value *sketch, const char *standard, const std::string &where, Frame &out) {
    const Value *plane = sketch ? sketch->get("plane") : nullptr;
    if (plane && plane->type == Value::OBJECT) {
        if (!free_plane(recipe, plane, where + ".plane", out)) return false;
    } else {
        const std::string name = plane ? plane->string() : standard;
        const NamedPlane *found = nullptr;
        for (const NamedPlane &p : PLANES)
            if (name == p.name) found = &p;
        if (!found) return recipe.fail(where + ".plane", "XY, XZ, YZ or {origin, x, normal} is expected");
        out.x = found->x;
        out.y = found->y;
        out.normal = found->normal;
    }
    out.origin = out.at(0, 0, recipe.number(sketch, "offset", 0, where));
    return recipe.ok();
}

bool read_sketch(Recipe &recipe, const Value *sketch, const char *standard_plane, const std::string &where, Sketch &out) {
    if (!sketch) return recipe.fail(where, "\"sketch\" is missing");
    if (!read_frame(recipe, sketch, standard_plane, where, out.frame)) return false;
    std::vector<Loop> loops;
    std::vector<Segment> edges;
    const Value *shapes = sketch->get("shapes");
    for (size_t i = 0; shapes && i < shapes->size(); ++i) {
        Loop loop;
        if (!read_shape(recipe, shapes->at(i), where + ".shapes[" + std::to_string(i) + "]", loop)) return false;
        loops.push_back(loop);
    }
    out.constrained = is_constrained(sketch);
    if (out.constrained && !solve_sketch(recipe, sketch, where, edges, loops, &out.freedom)) return false;
    std::string why;
    if (!chain_loops(edges, loops, &why)) return recipe.fail(where, why);
    if (loops.empty()) return recipe.fail(where, "the sketch is empty");
    return nest(loops, out.regions, &why) || recipe.fail(where, why);
}

}  // namespace daicad
