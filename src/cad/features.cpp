#include "features.hpp"

#include "sketch/shapes.hpp"

#include <algorithm>

namespace daicad {
namespace {

const int MAX_NESTING = 8, MAX_HOLES = 500;
const double THROUGH_OVERSHOOT = 1;     /* a through hole ends this far behind the part */
const double DRILL_TIP = 118;

struct Step {
    FeatureRun        &run;
    const Value       *spec;
    const std::string &where;
    int                nesting;

    Recipe &recipe() const { return run.recipe; }
    double number(const char *key, double fallback) const { return recipe().number(spec, key, fallback, where); }
};

bool read_noted_sketch(const Step &step, const char *standard_plane, Sketch &out) {
    const std::string at = step.where + ".sketch";
    if (!read_sketch(step.recipe(), step.spec->get("sketch"), standard_plane, at, out)) return false;
    if (out.constrained) step.run.sketches.push_back({ at, out.freedom });
    return true;
}

/* "chamfer": {"top": 1} or "fillet": {"bottom": 2} */
bool rim(const Step &step, const char *end, Rim &out) {
    for (const char *kind : { "fillet", "chamfer" }) {
        const Value *both = step.spec->get(kind);
        if (!both) continue;
        const std::string at = step.where + "." + kind;
        if (both->type != Value::OBJECT) return step.recipe().fail(at, "{\"top\": size, \"bottom\": size} is expected");
        if (!both->get(end)) continue;
        if (out.size > 0) return step.recipe().fail(at, "an end has a fillet or a chamfer, not both");
        out.size = step.recipe().required(both, end, at);
        out.round = kind[0] == 'f';
    }
    return step.recipe().ok();
}

bool extrude_feature(const Step &step, Body &out) {
    Sketch sketch;
    if (!read_noted_sketch(step, "XY", sketch)) return false;
    Extrusion how;
    if (step.spec->get("height")) {
        const double height = step.number("height", 0);
        const Value *symmetric = step.spec->get("symmetric");
        how.from = std::min(0.0, height);
        how.to = std::max(0.0, height);
        if (symmetric && symmetric->boolean) { how.from = -std::fabs(height) / 2; how.to = -how.from; }
    } else {
        how.from = step.recipe().required(step.spec, "from", step.where);
        how.to = step.recipe().required(step.spec, "to", step.where);
    }
    how.draft = radians(step.number("draft", 0));
    if (!rim(step, "bottom", how.bottom) || !rim(step, "top", how.top)) return false;
    std::string why;
    return extrude(step.run.build, sketch, how, out, &why) || step.recipe().fail(step.where, why);
}

/* Around the sketch's "y" axis (default) or its "x" axis, through its origin. */
bool revolve_feature(const Step &step, Body &out) {
    Sketch sketch;
    if (!read_noted_sketch(step, "XZ", sketch)) return false;
    const Value *about = step.spec->get("axis");
    const std::string name = about ? about->string() : "y";
    if (name != "x" && name != "y") return step.recipe().fail(step.where + ".axis", "\"x\" or \"y\" of the sketch");
    Axis axis{ sketch.frame.origin, sketch.frame.y, sketch.frame.x };
    if (name == "x") {
        axis = { sketch.frame.origin, sketch.frame.x, sketch.frame.y };
        for (Region &region : sketch.regions) {
            std::vector<Loop *> loops{ &region.outline };
            for (Loop &h : region.holes) loops.push_back(&h);
            for (Loop *loop : loops) {
                for (Segment &s : *loop) {
                    std::swap(s.a.x, s.a.y);
                    std::swap(s.b.x, s.b.y);
                    std::swap(s.centre.x, s.centre.y);
                    s.sweep = -s.sweep;     /* swapping the coordinates mirrors */
                }
                reverse(*loop);
            }
        }
    }
    const double from = radians(step.number("from", 0)), angle = radians(step.number("angle", 360));
    std::string why;
    return revolve(step.run.build, sketch.regions, axis, from, angle, out, &why) || step.recipe().fail(step.where, why);
}

bool sweep_feature(const Step &step, Body &out) {
    const Value *path = step.spec->get("path");
    if (!path) return step.recipe().fail(step.where, "\"path\" is missing");
    const std::string at = step.where + ".path";
    Frame plane;
    Loop line;
    if (!read_frame(step.recipe(), path, "XY", at, plane) || !read_path(step.recipe(), path, at, false, line)) return false;
    Sketch profile;
    if (!read_noted_sketch(step, "XY", profile)) return false;
    std::string why;
    return sweep(step.run.build, profile.regions, plane, line, out, &why) || step.recipe().fail(step.where, why);
}

/* "at": points, "circle": a bolt circle, "grid": rows and columns. */
bool hole_positions(const Step &step, std::vector<P2> &out) {
    Recipe &recipe = step.recipe();
    const Value *list = step.spec->get("at");
    for (size_t i = 0; list && i < list->size(); ++i) {
        double p[2];
        if (!recipe.point2(list->at(i), p, step.where + ".at[" + std::to_string(i) + "]")) return false;
        out.push_back({ p[0], p[1] });
    }
    if (const Value *circle = step.spec->get("circle")) {
        const std::string at = step.where + ".circle";
        double centre[2] = { 0, 0 };
        if (circle->get("center") && !recipe.point2(circle->get("center"), centre, at)) return false;
        const double r = recipe.required(circle, "r", at), first = radians(recipe.number(circle, "angle", 0, at));
        const int count = (int)recipe.required(circle, "count", at);
        if (count < 1 || count > MAX_HOLES) return recipe.fail(at, "1 to 500 holes are expected");
        for (int i = 0; i < count; ++i)
            out.push_back({ centre[0] + r * std::cos(first + TAU * i / count), centre[1] + r * std::sin(first + TAU * i / count) });
    }
    if (const Value *grid = step.spec->get("grid")) {
        const std::string at = step.where + ".grid";
        double origin[2] = { 0, 0 }, size[2], count[2];
        if (grid->get("origin") && !recipe.point2(grid->get("origin"), origin, at)) return false;
        if (!recipe.point2(grid->get("step"), size, at) || !recipe.point2(grid->get("count"), count, at)) return false;
        if (count[0] < 1 || count[1] < 1 || count[0] * count[1] > MAX_HOLES) return recipe.fail(at, "1 to 500 holes are expected");
        for (int y = 0; y < (int)count[1]; ++y)
            for (int x = 0; x < (int)count[0]; ++x)
                out.push_back({ origin[0] + x * size[0], origin[1] + y * size[1] });
    }
    return !out.empty() || recipe.fail(step.where, "give \"at\", \"circle\" or \"grid\"");
}

bool hole_shape(const Step &step, Hole &h) {
    Recipe &recipe = step.recipe();
    h.diameter = recipe.required(step.spec, "d", step.where);
    const Value *depth = step.spec->get("depth");
    h.through = !depth || (depth->type == Value::STRING && depth->str == "through");
    if (!h.through) h.depth = recipe.number(depth, step.where + ".depth");
    h.tip = radians(step.number("tip", h.through ? 0 : DRILL_TIP));
    if (const Value *bore = step.spec->get("counterbore")) {
        h.bore = recipe.required(bore, "d", step.where + ".counterbore");
        h.bore_depth = recipe.required(bore, "depth", step.where + ".counterbore");
    }
    if (const Value *sink = step.spec->get("countersink")) {
        h.sink = recipe.required(sink, "d", step.where + ".countersink");
        h.sink_angle = radians(recipe.number(sink, "angle", 90, step.where + ".countersink"));
    }
    return recipe.ok();
}

/* Drills from the sketch plane against its normal ("flip" turns it round). */
bool hole_feature(const Step &step, Body &out) {
    Frame plane;
    std::vector<P2> at;
    Hole hole;
    if (!read_frame(step.recipe(), step.spec, "XY", step.where, plane) || !hole_positions(step, at) || !hole_shape(step, hole))
        return false;
    const Value *flip = step.spec->get("flip");
    const V3 down = flip && flip->boolean ? plane.normal : mul(plane.normal, -1);
    for (P2 p : at) {
        const V3 position = plane.at(p.x, p.y);
        Hole one = hole;
        if (one.through) {
            double far = 0;
            for (const daiblock::Poly &poly : step.run.part.polys)
                for (const V3 &v : poly.pts) far = std::max(far, dot(sub(v, position), down));
            if (far <= 0) return step.recipe().fail(step.where, "there is nothing to drill through in that direction");
            one.depth = far + THROUGH_OVERSHOOT;
        }
        Body tool;
        std::string why;
        if (!hole_tool(step.run.build, one, position, down, tool, &why)) return step.recipe().fail(step.where, why);
        gather(out, tool);
    }
    return true;
}

bool body_feature(const Step &step, Body &out) {
    if (step.nesting >= MAX_NESTING) return step.recipe().fail(step.where, "bodies are nested too deeply");
    Body outer;
    outer.polys.swap(step.run.part.polys);
    const bool good = apply_features(step.run, step.spec->get("features"), step.where + ".features");
    out.polys.swap(step.run.part.polys);
    step.run.part.polys.swap(outer.polys);
    return good;
}

struct FeatureKind {
    const char *name;
    Combine usual;
    bool (*build)(const Step &, Body &);
};

const FeatureKind FEATURES[] = {
    { "extrude", Combine::ADD, extrude_feature }, { "revolve", Combine::ADD, revolve_feature },
    { "sweep", Combine::ADD, sweep_feature },     { "hole", Combine::CUT, hole_feature },
    { "body", Combine::ADD, body_feature },
};

bool mode_of(const Step &step, Combine usual, Combine *out) {
    const Value *mode = step.spec->get("mode");
    const std::string name = mode ? mode->string() : "";
    *out = usual;
    if (name == "add") *out = Combine::ADD;
    else if (name == "cut") *out = Combine::CUT;
    else if (name == "intersect") *out = Combine::INTERSECT;
    else if (!name.empty()) return step.recipe().fail(step.where + ".mode", "add, cut or intersect");
    return true;
}

bool apply_one(const Step &step, bool first) {
    const Value *type = step.spec->get("type");
    const std::string name = type ? type->string() : "";
    for (const FeatureKind &kind : FEATURES) {
        if (name != kind.name) continue;
        Combine how;
        Body made;
        if (!mode_of(step, kind.usual, &how) || !kind.build(step, made) || !step.recipe().ok()) return false;
        const V3 turned = step.recipe().point3(step.spec, "rotate", v3(0, 0, 0), step.where);
        const V3 moved = step.recipe().point3(step.spec, "move", v3(0, 0, 0), step.where);
        if (length(turned) > 0 || length(moved) > 0) move_body(made, rigid(turned, moved), step.run.build.table);
        if (first && how != Combine::ADD) return step.recipe().fail(step.where, "the first feature has to add material");
        if (first) step.run.part = made;
        else combine(step.run.part, made, how);
        if (step.run.part.polys.empty()) return step.recipe().fail(step.where, "nothing is left of the part");
        return true;
    }
    return step.recipe().fail(step.where, "unknown feature \"" + name + "\" (extrude, revolve, sweep, hole, body)");
}

}  // namespace

bool apply_features(FeatureRun &run, const Value *features, const std::string &where) {
    if (!features || !features->size()) return run.recipe.fail(where, "at least one feature is expected");
    /* A nested body starts from nothing, its depth is the number of brackets. */
    const int nesting = (int)std::count(where.begin(), where.end(), '[');
    for (size_t i = 0; i < features->size(); ++i) {
        const std::string at = where + "[" + std::to_string(i) + "]";
        if (!apply_one({ run, features->at(i), at, nesting }, i == 0)) return false;
    }
    return run.recipe.ok();
}

}  // namespace daicad
