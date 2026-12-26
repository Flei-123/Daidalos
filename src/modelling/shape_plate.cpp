// A flat outline of straight sides and round corners given a depth, with a
// rounded rim: signs, panes, plates.
#include "flat.hpp"
#include "shapes.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const int kArcSteps = 8;      /* per rounded corner */

/* A round arc between the two sides; `radius` is cut to what the shorter
 * side has room for, half of it belongs to the next corner. */
void round_corner(Point before, Point at, Point after, double radius, std::vector<Point> &out) {
    const Point in = unit(before - at), on = unit(after - at);
    const double half = std::acos(std::max(-1.0, std::min(1.0, in.x * on.x + in.y * on.y))) / 2;
    const double room = 0.499 * std::min(std::hypot(before.x - at.x, before.y - at.y), std::hypot(after.x - at.x, after.y - at.y));
    const double cut = std::min(room, radius / std::max(1e-6, std::tan(half)));
    if (radius <= 0 || cut < 1e-9) { out.push_back(at); return; }
    const double r = cut * std::tan(half), to_centre = r / std::sin(half);
    const Point middle = unit({ in.x + on.x, in.y + on.y });
    const Point centre{ at.x + middle.x * to_centre, at.y + middle.y * to_centre };
    const Point from = Point{ at.x + in.x * cut, at.y + in.y * cut } - centre;
    const Point to = Point{ at.x + on.x * cut, at.y + on.y * cut } - centre;
    const double sweep = std::atan2(turn(from, to), from.x * to.x + from.y * to.y);
    for (int i = 0; i <= kArcSteps; ++i) {
        const double a = sweep * i / kArcSteps, c = std::cos(a), s = std::sin(a);
        out.push_back({ centre.x + from.x * c - from.y * s, centre.y + from.x * s + from.y * c });
    }
}

bool read_outline(const Json &spec, std::vector<Point> &out, std::string *err) {
    const Json *list = spec.get("outline");
    if (!list || list->size() < 3) return fail(err, "a plate needs an \"outline\" of at least three [x, y, corner radius]");
    std::vector<Point> corners;
    for (const Json *p : list->items) {
        if (p->size() < 2) return fail(err, "a corner of the outline is [x, y] or [x, y, radius]");
        corners.push_back({ p->at(0)->num(), p->at(1)->num() });
    }
    const size_t n = corners.size();
    for (size_t i = 0; i < n; ++i) {
        const Json *radius = list->at(i)->at(2);
        round_corner(corners[(i + n - 1) % n], corners[i], corners[(i + 1) % n], radius ? radius->num() : 0, out);
    }
    if (area(out) < 0) std::reverse(out.begin(), out.end());
    return std::fabs(area(out)) > 1e-12 || fail(err, "the outline of the plate has no area");
}

} // namespace

bool build_plate(const Json &spec, const ShapeContext &, TriMesh &out, std::string *err) {
    std::vector<Point> outline;
    return read_outline(spec, outline, err) && extrude({ outline }, spec, out, err);
}

} // namespace daimodel
