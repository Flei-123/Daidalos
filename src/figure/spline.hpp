// A curve through control points and how a chain of fixed lengths lies along it.
// Shared by the living chain (tentacle.*) and the clips of a recipe (modelling/spline_clip.*).
#pragma once

#include "math.hpp"
#include "modelling/curve.hpp"

#include <vector>

namespace daifigure {

const int SPLINE_SAMPLES = 24;      // per control point

// From `root`, leaving it along `along`, through every point in turn. Points that
// coincide with the one before are skipped, they have no direction.
inline std::vector<dai_vec3> spline_through(dai_vec3 root, dai_vec3 along, const std::vector<dai_vec3> &points) {
    std::vector<dai_vec3> knot{ root };
    for (const dai_vec3 &p : points)
        if (length(sub(p, knot.back())) > 1e-4f) knot.push_back(p);
    if (knot.size() < 2) return { root, add(root, along) };
    // One more at either end: it says which way the curve sets off and arrives.
    knot.insert(knot.begin(), sub(root, scaled(along, length(sub(knot[1], root)))));
    knot.push_back(add(knot.back(), sub(knot.back(), knot[knot.size() - 2])));
    std::vector<double> at{ 0 };
    for (size_t i = 1; i < knot.size(); ++i) at.push_back(at.back() + length(sub(knot[i], knot[i - 1])));

    std::vector<dai_vec3> out{ root };
    for (size_t k = 1; k + 2 < knot.size(); ++k)
        for (int s = 1; s <= SPLINE_SAMPLES; ++s) {
            const double t = at[k] + (at[k + 1] - at[k]) * s / SPLINE_SAMPLES;
            const auto axis = [&](float dai_vec3::*c) {
                return (float)daimodel::curve(knot[k - 1].*c, knot[k].*c, knot[k + 1].*c, knot[k + 2].*c,
                                              at[k - 1], at[k], at[k + 1], at[k + 2], t);
            };
            out.push_back({ axis(&dai_vec3::x), axis(&dai_vec3::y), axis(&dai_vec3::z) });
        }
    return out;
}

// Where the line a..b leaves the ball of radius r round `centre`; a lies inside, b outside.
inline dai_vec3 leaves_ball(dai_vec3 centre, float r, dai_vec3 a, dai_vec3 b) {
    const dai_vec3 way = sub(b, a), from = sub(a, centre);
    const float aa = dot(way, way), half = dot(from, way), c = dot(from, from) - r * r;
    if (aa <= 0) return b;
    const float t = (-half + std::sqrt(std::max(0.f, half * half - aa * c))) / aa;
    return add(a, scaled(way, std::max(0.f, std::min(1.f, t))));
}

// Unit direction per segment when every joint sits on the dense curve; what is longer
// than the curve goes straight on.
inline void lie_along(const std::vector<dai_vec3> &curve, const std::vector<float> &lengths, std::vector<dai_vec3> *out) {
    size_t next = 1;
    dai_vec3 at = curve.front(), last = unit(sub(curve[1], curve[0]));
    out->resize(lengths.size());
    for (size_t i = 0; i < lengths.size(); ++i) {
        while (next < curve.size() && length(sub(curve[next], at)) < lengths[i]) ++next;
        if (next < curve.size()) last = unit(sub(leaves_ball(at, lengths[i], curve[next - 1], curve[next]), at), last);
        at = add(at, scaled(last, lengths[i]));
        (*out)[i] = last;
    }
}

}  // namespace daifigure
