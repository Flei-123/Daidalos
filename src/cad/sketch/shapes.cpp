#include "shapes.hpp"

#include "../geometry.hpp"

#include <algorithm>

namespace daicad {
namespace {

const int MAX_SIDES = 360;

Loop through(const std::vector<P2> &points) {
    Loop loop;
    for (size_t i = 0; i < points.size(); ++i) loop.push_back(line_segment(points[i], points[(i + 1) % points.size()]));
    return loop;
}

bool place(Recipe &recipe, const Value *shape, const std::string &where, P2 *at) {
    double p[2] = { 0, 0 };
    if (shape->get("at") && !recipe.point2(shape->get("at"), p, where + ".at")) return false;
    *at = { p[0], p[1] };
    return true;
}

/* "r" or "d" */
double radius_of(Recipe &recipe, const Value *shape, const std::string &where) {
    const double r = shape->get("d") ? recipe.required(shape, "d", where) / 2 : recipe.required(shape, "r", where);
    if (r <= 0) recipe.fail(where, "the radius must be above 0");
    return r;
}

bool rect(Recipe &recipe, const Value *shape, const std::string &where, Loop &out) {
    P2 at;
    double size[2];
    if (!place(recipe, shape, where, &at) || !recipe.point2(shape->get("size"), size, where + ".size")) return false;
    if (size[0] <= 0 || size[1] <= 0) return recipe.fail(where, "the size must be above 0");
    const Value *centred = shape->get("centered");
    if (centred && centred->boolean) at = at - P2{ size[0] / 2, size[1] / 2 };
    out = through({ at, at + P2{ size[0], 0 }, at + P2{ size[0], size[1] }, at + P2{ 0, size[1] } });
    return true;
}

bool circle(Recipe &recipe, const Value *shape, const std::string &where, Loop &out) {
    P2 at;
    if (!place(recipe, shape, where, &at)) return false;
    const double r = radius_of(recipe, shape, where);
    if (!recipe.ok()) return false;
    out = circle_loop(at, r);
    return true;
}

bool ngon(Recipe &recipe, const Value *shape, const std::string &where, Loop &out) {
    P2 at;
    if (!place(recipe, shape, where, &at)) return false;
    const int sides = (int)recipe.required(shape, "sides", where);
    if (sides < 3 || sides > MAX_SIDES) return recipe.fail(where, "3 to 360 sides are expected");
    const double r = shape->get("across_flats")
                         ? recipe.required(shape, "across_flats", where) / 2 / std::cos(PI / sides)
                         : radius_of(recipe, shape, where);
    const double first = radians(recipe.number(shape, "angle", 0, where));
    if (!recipe.ok() || r <= 0) return recipe.fail(where, "the size must be above 0");
    std::vector<P2> points;
    for (int i = 0; i < sides; ++i)
        points.push_back(at + P2{ std::cos(first + TAU * i / sides), std::sin(first + TAU * i / sides) } * r);
    out = through(points);
    return true;
}

bool slot(Recipe &recipe, const Value *shape, const std::string &where, Loop &out) {
    double a[2], b[2];
    if (!recipe.point2(shape->get("from"), a, where + ".from") || !recipe.point2(shape->get("to"), b, where + ".to"))
        return false;
    const double r = radius_of(recipe, shape, where);
    const P2 from{ a[0], a[1] }, to{ b[0], b[1] }, u = unit2(to - from), side = P2{ -u.y, u.x } * r;
    if (!recipe.ok() || length2(to - from) < 1e-9) return recipe.fail(where, "a slot needs two different centres");
    out = { line_segment(from - side, to - side), arc_segment(to - side, to + side, to, true),
            line_segment(to + side, from + side), arc_segment(from + side, from - side, from, true) };
    return true;
}

bool polygon(Recipe &recipe, const Value *shape, const std::string &where, Loop &out) {
    const Value *list = shape->get("points");
    if (!list || list->size() < 3) return recipe.fail(where, "\"points\" lists at least three [x, y]");
    std::vector<P2> points;
    for (size_t i = 0; i < list->size(); ++i) {
        double p[2];
        if (!recipe.point2(list->at(i), p, where + ".points")) return false;
        points.push_back({ p[0], p[1] });
    }
    out = through(points);
    return true;
}

bool path(Recipe &recipe, const Value *shape, const std::string &where, Loop &out) {
    return read_path(recipe, shape, where, true, out);
}

struct ShapeKind {
    const char *name;
    bool (*read)(Recipe &, const Value *, const std::string &, Loop &);
};

const ShapeKind SHAPES[] = { { "rect", rect }, { "circle", circle }, { "ngon", ngon },
                             { "slot", slot }, { "polygon", polygon }, { "path", path } };

struct Corner { size_t at; double size; bool chamfer; };

/* "fillet"/"chamfer" round every corner, "corners": [{"at", "fillet"}] single ones. */
bool corners(Recipe &recipe, const Value *shape, const std::string &where, Loop &loop) {
    std::vector<Corner> wanted;
    for (const char *key : { "fillet", "chamfer" }) {
        if (!shape->get(key)) continue;
        const double size = recipe.required(shape, key, where);
        for (size_t i = 0; i < loop.size(); ++i) wanted.push_back({ i, size, key[0] == 'c' });
    }
    const Value *list = shape->get("corners");
    for (size_t i = 0; list && i < list->size(); ++i) {
        const Value *c = list->at(i);
        const int at = (int)recipe.required(c, "at", where + ".corners");
        if (at < 0 || at >= (int)loop.size()) return recipe.fail(where + ".corners", "there is no corner " + std::to_string(at));
        const bool chamfer = c->get("chamfer") != nullptr;
        wanted.push_back({ (size_t)at, recipe.required(c, chamfer ? "chamfer" : "fillet", where + ".corners"), chamfer });
    }
    /* From the last corner down, so the earlier indices stay true. */
    std::stable_sort(wanted.begin(), wanted.end(), [](const Corner &a, const Corner &b) { return a.at > b.at; });
    for (size_t i = 0; i < wanted.size() && recipe.ok(); ++i) {
        std::string why;
        if (i && wanted[i].at == wanted[i - 1].at) return recipe.fail(where, "a corner is rounded twice");
        if (!round_corner(loop, wanted[i].at, wanted[i].size, wanted[i].chamfer, &why)) return recipe.fail(where, why);
    }
    return recipe.ok();
}

}  // namespace

bool read_shape(Recipe &recipe, const Value *shape, const std::string &where, Loop &out) {
    const Value *type = shape->get("type");
    const std::string name = type ? type->string() : "";
    for (const ShapeKind &kind : SHAPES)
        if (name == kind.name) return kind.read(recipe, shape, where, out) && corners(recipe, shape, where, out);
    return recipe.fail(where, "unknown shape \"" + name + "\" (rect, circle, ngon, slot, polygon, path)");
}

}  // namespace daicad
