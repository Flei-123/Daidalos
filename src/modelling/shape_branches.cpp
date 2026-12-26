// The wood of a growth: one closed tapering tube per branch. A thin one begins
// inside the thick one it leaves, so nothing has to be welded where they part.
// With "load" it is what lies on that wood instead: snow, moss.
#include "shapes.hpp"
#include "sweep.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kHoldsAll = 0.5, kHoldsNone = 0.85;    /* the y of a branch's direction: level wood carries, steep wood sheds */
const double kSunk = 0.45;                          /* of its radius a load lies above the middle of the wood */
const double kLeast = 0.15;                         /* share of a full load that is still drawn */

struct Settings {
    double thinnest = 0, thickest = 1e9;    /* radius where a branch begins */
    double ring = 0.5;                      /* metres between two rings */
    double thick_sides = 10, thin_sides = 3;
    double load = 0;                        /* metres it is higher than the wood */
};

int sides_of(const Settings &s, double radius, double widest) {
    const double share = std::sqrt(radius / widest);
    return std::max(3, static_cast<int>(std::lround(s.thin_sides + (s.thick_sides - s.thin_sides) * share)));
}

double carries(const Branch &b, size_t i) {
    const V3 way = normalise(sub(b.points[std::min(i + 1, b.points.size() - 1)], b.points[i ? i - 1 : 0]));
    return std::max(0.0, std::min(1.0, (kHoldsNone - std::fabs(way.y)) / (kHoldsNone - kHoldsAll)));
}

/* The stretches of a branch that are level enough, each a branch of its own. */
std::vector<Branch> loads(const Branch &b, double load) {
    std::vector<Branch> out;
    bool lies = false;
    for (size_t i = 0; i < b.points.size(); ++i) {
        const double share = carries(b, i);
        if (share < kLeast) { lies = false; continue; }
        if (!lies) out.emplace_back();
        /* a rounded beginning, not a cut one */
        const double radius = (lies ? share : kLeast) * (b.radii[i] + load / 2);
        lies = true;
        out.back().points.push_back(add(b.points[i], v3(0, kSunk * b.radii[i] + load / 2, 0)));
        out.back().radii.push_back(radius);
    }
    out.erase(std::remove_if(out.begin(), out.end(), [](const Branch &s) { return s.points.size() < 3; }), out.end());
    return out;
}

} // namespace

bool build_branches(const Json &spec, const ShapeContext &ctx, TriMesh &out, std::string *err) {
    const Growth *growth = growth_of(spec, ctx.growths, err);
    if (!growth) return false;
    Settings s;
    range(spec, "thickness", &s.thinnest, &s.thickest);
    range(spec, "sides", &s.thick_sides, &s.thin_sides);
    s.ring = number(spec, "ring", s.ring);
    s.load = number(spec, "load", s.load);
    if (s.ring <= 0) return fail(err, "\"ring\" is a length in metres");
    double widest = 0;
    for (const Branch &b : growth->branches) widest = std::max(widest, b.radii.front());
    for (const Branch &b : growth->branches) {
        const double radius = b.radii.front();
        if (radius < s.thinnest || radius >= s.thickest) continue;
        for (const Branch &drawn : s.load > 0 ? loads(b, s.load) : std::vector<Branch>{ b })
            append(out, tapered_tube(drawn.points, drawn.radii, s.ring, sides_of(s, radius, widest)));
    }
    return !out.empty() || fail(err, "no branch has a \"thickness\" inside this range");
}

} // namespace daimodel
