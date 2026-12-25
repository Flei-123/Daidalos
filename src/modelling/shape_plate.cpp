// A flat outline of straight sides and round corners given a depth, with a
// rounded rim: letters, signs, panes, plates.
#include "shapes.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kQuarter = 1.57079632679489661923;
const int kArcSteps = 8;      /* per rounded corner */

struct Point { double x, y; };

Point operator-(Point a, Point b) { return { a.x - b.x, a.y - b.y }; }
double turn(Point a, Point b) { return a.x * b.y - a.y * b.x; }
Point unit(Point a) { const double l = std::max(1e-12, std::hypot(a.x, a.y)); return { a.x / l, a.y / l }; }

double area(const std::vector<Point> &loop) {
    double sum = 0;
    for (size_t i = 0; i < loop.size(); ++i) sum += turn(loop[i], loop[(i + 1) % loop.size()]);
    return sum / 2;
}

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

/* Every side moves inwards by `by`; the loop runs counter clockwise. */
std::vector<Point> inset(const std::vector<Point> &loop, double by) {
    std::vector<Point> out;
    const size_t n = loop.size();
    for (size_t i = 0; i < n; ++i) {
        const Point a = unit(loop[i] - loop[(i + n - 1) % n]), b = unit(loop[(i + 1) % n] - loop[i]);
        const double k = by / std::max(0.2, 1 + a.x * b.x + a.y * b.y);
        out.push_back({ loop[i].x - (a.y + b.y) * k, loop[i].y + (a.x + b.x) * k });
    }
    return out;
}

bool inside(Point p, Point a, Point b, Point c) {
    return turn(b - a, p - a) > 0 && turn(c - b, p - b) > 0 && turn(a - c, p - c) > 0;
}

/* Ears of a counter clockwise loop that may have hollows. */
std::vector<uint32_t> triangulate(const std::vector<Point> &loop) {
    std::vector<uint32_t> left, out;
    for (uint32_t i = 0; i < loop.size(); ++i) left.push_back(i);
    size_t at = 0, tried = 0;
    while (left.size() > 3 && tried <= left.size()) {
        const size_t n = left.size();
        const uint32_t a = left[at % n], b = left[(at + 1) % n], c = left[(at + 2) % n];
        bool ear = turn(loop[b] - loop[a], loop[c] - loop[b]) > 0;
        for (size_t i = 0; ear && i < n; ++i) ear = !inside(loop[left[i]], loop[a], loop[b], loop[c]);
        ++at;
        ++tried;
        if (!ear) continue;
        out.insert(out.end(), { a, b, c });
        left.erase(left.begin() + static_cast<long>(at % n));
        tried = 0;
    }
    if (left.size() == 3) out.insert(out.end(), left.begin(), left.end());
    return out;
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

/* From the front cap over the rim to the back cap. */
void sweep_loops(const std::vector<std::vector<Point>> &loops, const std::vector<double> &depth, TriMesh &out) {
    const uint32_t n = static_cast<uint32_t>(loops[0].size());
    for (size_t k = 0; k < loops.size(); ++k)
        for (Point p : loops[k]) out.pos.push_back(v3(p.x, p.y, depth[k]));
    for (uint32_t k = 0; k + 1 < loops.size(); ++k)
        for (uint32_t i = 0; i < n; ++i) {
            const uint32_t a = k * n + i, b = k * n + (i + 1) % n;
            out.idx.insert(out.idx.end(), { a, a + n, b + n, a, b + n, b });
        }
    const uint32_t last = static_cast<uint32_t>(loops.size() - 1) * n;
    const std::vector<uint32_t> cap = triangulate(loops[0]);
    for (size_t t = 0; t < cap.size(); t += 3)
        out.idx.insert(out.idx.end(), { cap[t], cap[t + 1], cap[t + 2], last + cap[t], last + cap[t + 2], last + cap[t + 1] });
}

} // namespace

bool build_plate(const Json &spec, const ShapeContext &, TriMesh &out, std::string *err) {
    std::vector<Point> outline;
    if (!read_outline(spec, outline, err)) return false;
    const double depth = number(spec, "depth", 0.1), rim = number(spec, "rim", 0), shrink = number(spec, "inset", 0);
    if (depth <= 0 || rim < 0 || rim * 2 > depth) return fail(err, "a plate's \"depth\" is above 0 and its \"rim\" at most half of it");
    const int steps = rim > 0 ? std::max(1, integer(spec, "rim_steps", 4)) : 0;
    std::vector<std::vector<Point>> loops;
    std::vector<double> z;
    for (int side : { 1, -1 })
        for (int i = 0; i <= steps; ++i) {
            const double a = steps ? kQuarter * (side > 0 ? i : steps - i) / steps : kQuarter;
            loops.push_back(inset(outline, shrink + rim * (1 - std::sin(a))));
            z.push_back(side * (depth / 2 - rim * (1 - std::cos(a))));
        }
    sweep_loops(loops, z, out);
    return true;
}

} // namespace daimodel
