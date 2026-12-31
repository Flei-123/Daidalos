#include "shapes.hpp"

#include "../geometry.hpp"

namespace daicad {
namespace {

/* The centre of an arc of radius r from a to b. */
bool centre_by_radius(P2 a, P2 b, double r, bool ccw, bool large, P2 *out) {
    const P2 chord = b - a;
    const double half = length2(chord) / 2;
    if (half <= 0 || r < half - 1e-9) return false;
    const double height = std::sqrt(std::max(0.0, r * r - half * half));
    const P2 u = unit2(chord), left{ -u.y, u.x };
    *out = a + chord * 0.5 + left * (ccw != large ? height : -height);
    return true;
}

bool path_step(Recipe &recipe, const Value *step, const std::string &where, P2 from, Loop &out) {
    double p[2], c[2];
    if (step->type == Value::ARRAY) {
        if (!recipe.point2(step, p, where)) return false;
        out.push_back(line_segment(from, { p[0], p[1] }));
        return true;
    }
    if (!recipe.point2(step->get("to"), p, where + ".to")) return false;
    const P2 to{ p[0], p[1] };
    const Value *ccw = step->get("ccw"), *large = step->get("large"), *tangent = step->get("tangent");
    const bool left = !ccw || ccw->boolean;
    if (step->get("center")) {
        if (!recipe.point2(step->get("center"), c, where + ".center")) return false;
        const P2 centre{ c[0], c[1] };
        if (std::fabs(length2(from - centre) - length2(to - centre)) > 1e-6)
            return recipe.fail(where, "the ends of the arc are not equally far from its centre");
        out.push_back(arc_segment(from, to, centre, left));
    } else if (step->get("r")) {
        P2 centre;
        if (!centre_by_radius(from, to, recipe.required(step, "r", where), left, large && large->boolean, &centre))
            return recipe.fail(where, "the radius is too small to reach the point");
        out.push_back(arc_segment(from, to, centre, left));
    } else if (tangent && tangent->boolean) {
        if (out.empty()) return recipe.fail(where, "a tangent arc needs an edge before it");
        const P2 t = out.back().tangent(1), normal{ -t.y, t.x };
        const double across = dot2(to - from, normal);
        if (std::fabs(across) < 1e-9) return recipe.fail(where, "the point lies straight ahead: use a line");
        const double r = dot2(to - from, to - from) / (2 * across);    /* signed: left is positive */
        out.push_back(arc_segment(from, to, from + normal * r, r > 0));
    } else {
        out.push_back(line_segment(from, to));
    }
    return true;
}

}  // namespace

bool read_path(Recipe &recipe, const Value *path, const std::string &where, bool close, Loop &out) {
    double p[2];
    if (!recipe.point2(path->get("start"), p, where + ".start")) return false;
    const P2 start{ p[0], p[1] };
    const Value *steps = path->get("to");
    if (!steps || !steps->size()) return recipe.fail(where, "\"to\" lists the points after the start");
    P2 at = start;
    for (size_t i = 0; i < steps->size(); ++i) {
        if (!path_step(recipe, steps->at(i), where + ".to[" + std::to_string(i) + "]", at, out)) return false;
        at = out.back().b;
    }
    if (close && length2(at - start) > 1e-9) out.push_back(line_segment(at, start));
    if (close) out.back().b = start;
    return true;
}

}  // namespace daicad
