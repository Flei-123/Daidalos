#include "flat.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kQuarter = 1.57079632679489661923;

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

bool same(Point a, Point b) { return a.x == b.x && a.y == b.y; }

/* `rim`: a corner on a side counts as well. Cutting along it would leave a body
 * without area behind. Its own corners never do, nor their twins at the cut to a hole. */
bool blocks(Point p, Point a, Point b, Point c, bool rim) {
    if (same(p, a) || same(p, b) || same(p, c)) return false;
    const double least = std::min({ turn(b - a, p - a), turn(c - b, p - b), turn(a - c, p - c) });
    return rim ? least >= 0 : least > 0;
}

/* The hole's corner furthest to the right sees the outline that way: cutting
 * from one to the other and back makes one loop of both. */
void join_hole(const std::vector<Point> &points, const std::vector<uint32_t> &hole, std::vector<uint32_t> &loop) {
    size_t from = 0;
    for (size_t i = 1; i < hole.size(); ++i)
        if (points[hole[i]].x > points[hole[from]].x) from = i;
    const Point p = points[hole[from]];
    const auto crosses = [&](Point q) {
        for (const std::vector<uint32_t> *ring : { &hole, const_cast<const std::vector<uint32_t> *>(&loop) })
            for (size_t i = 0; i < ring->size(); ++i) {
                const Point a = points[(*ring)[i]], b = points[(*ring)[(i + 1) % ring->size()]];
                if (turn(q - p, a - p) * turn(q - p, b - p) < 0 && turn(b - a, p - a) * turn(b - a, q - a) < 0) return true;
            }
        return false;
    };
    size_t to = loop.size();
    double nearest = 1e300;
    for (size_t i = 0; i < loop.size(); ++i) {
        const Point q = points[loop[i]];
        const double away = std::hypot(q.x - p.x, q.y - p.y);
        if (away < nearest && !crosses(q)) { nearest = away; to = i; }
    }
    if (to == loop.size()) return;
    std::vector<uint32_t> cut;
    for (size_t i = 0; i <= hole.size(); ++i) cut.push_back(hole[(from + i) % hole.size()]);
    cut.push_back(loop[to]);
    loop.insert(loop.begin() + static_cast<long>(to) + 1, cut.begin(), cut.end());
}

/* Ears of a counter clockwise loop that may have hollows. Nearly straight sides can
 * leave none with a free rim, then corners on it are let pass. */
std::vector<uint32_t> triangulate(const std::vector<Point> &points, std::vector<uint32_t> left) {
    std::vector<uint32_t> out;
    size_t at = 0, tried = 0;
    while (left.size() > 3 && tried <= 2 * left.size()) {
        const size_t n = left.size();
        const uint32_t a = left[at % n], b = left[(at + 1) % n], c = left[(at + 2) % n];
        const bool rim = tried <= n;
        bool ear = turn(points[b] - points[a], points[c] - points[b]) > 0;
        for (size_t i = 0; ear && i < n; ++i) ear = !blocks(points[left[i]], points[a], points[b], points[c], rim);
        ++at;
        ++tried;
        if (!ear) continue;
        out.insert(out.end(), { a, b, c });
        left.erase(left.begin() + static_cast<long>(at % n));
        tried = 0;
    }
    if (left.size() != 3) return {};
    out.insert(out.end(), left.begin(), left.end());
    return out;
}

std::vector<uint32_t> cap(const std::vector<std::vector<Point>> &rings) {
    std::vector<Point> points;
    std::vector<std::vector<uint32_t>> loops;
    for (const std::vector<Point> &ring : rings) {
        loops.emplace_back();
        for (Point p : ring) {
            loops.back().push_back(static_cast<uint32_t>(points.size()));
            points.push_back(p);
        }
    }
    /* From right to left, so that no cut runs through a hole that is still to come. */
    const auto right = [&](const std::vector<uint32_t> &loop) {
        double x = -1e300;
        for (uint32_t i : loop) x = std::max(x, points[i].x);
        return x;
    };
    std::sort(loops.begin() + 1, loops.end(),
              [&](const std::vector<uint32_t> &a, const std::vector<uint32_t> &b) { return right(a) > right(b); });
    for (size_t i = 1; i < loops.size(); ++i) join_hole(points, loops[i], loops[0]);
    return triangulate(points, loops[0]);
}

} // namespace

Point operator-(Point a, Point b) { return { a.x - b.x, a.y - b.y }; }
double turn(Point a, Point b) { return a.x * b.y - a.y * b.x; }
Point unit(Point a) { const double l = std::max(1e-12, std::hypot(a.x, a.y)); return { a.x / l, a.y / l }; }

double area(const std::vector<Point> &loop) {
    double sum = 0;
    for (size_t i = 0; i < loop.size(); ++i) sum += turn(loop[i], loop[(i + 1) % loop.size()]);
    return sum / 2;
}

bool extrude(const std::vector<std::vector<Point>> &rings, const Json &spec, TriMesh &out, std::string *err) {
    const double depth = number(spec, "depth", 0.1), rim = number(spec, "rim", 0), shrink = number(spec, "inset", 0);
    if (depth <= 0 || rim < 0 || rim * 2 > depth) return fail(err, "\"depth\" is above 0 and \"rim\" at most half of it");
    const int steps = rim > 0 ? std::max(1, integer(spec, "rim_steps", 4)) : 0;
    const uint32_t start = static_cast<uint32_t>(out.pos.size());
    std::vector<std::vector<Point>> front;
    uint32_t n = 0, layers = 0;
    for (int side : { 1, -1 })
        for (int i = 0; i <= steps; ++i, ++layers) {
            const double a = steps ? kQuarter * (side > 0 ? i : steps - i) / steps : kQuarter;
            const double z = side * (depth / 2 - rim * (1 - std::cos(a)));
            n = 0;
            for (const std::vector<Point> &ring : rings) {
                const std::vector<Point> loop = inset(ring, shrink + rim * (1 - std::sin(a)));
                for (Point p : loop) out.pos.push_back(v3(p.x, p.y, z));
                n += static_cast<uint32_t>(loop.size());
                if (!layers) front.push_back(loop);
            }
        }
    uint32_t first = start;
    for (uint32_t k = 0; k + 1 < layers; ++k)
        for (const std::vector<Point> &ring : rings) {
            const uint32_t size = static_cast<uint32_t>(ring.size());
            for (uint32_t i = 0; i < size; ++i) {
                const uint32_t a = first + i, b = first + (i + 1) % size;
                out.idx.insert(out.idx.end(), { a, a + n, b + n, a, b + n, b });
            }
            first += size;
        }
    const uint32_t last = start + (layers - 1) * n;
    const std::vector<uint32_t> faces = cap(front);
    if (faces.empty()) return fail(err, "the outline crosses itself");
    for (size_t t = 0; t < faces.size(); t += 3)
        out.idx.insert(out.idx.end(), { start + faces[t], start + faces[t + 1], start + faces[t + 2],
                                        last + faces[t], last + faces[t + 2], last + faces[t + 1] });
    return true;
}

} // namespace daimodel
