#include "hull.hpp"

#include "mask.hpp"

#include <algorithm>
#include <cmath>

namespace daimodel {

namespace {

const double kSliceStep = 0.01;      /* metres between two prepared outlines */
const size_t kMaxSlices = 600;
const int    kCurveSteps = 6;        /* line pieces between two outline points */

/* A smooth curve through b and c with its neighbours a and d; the spacing of
 * the four counts, so a short gap next to a long one does not overshoot. */
double curve(double a, double b, double c, double d, double ta, double tb, double tc, double td, double t) {
    const double w = tc - tb;
    if (w <= 0) return b;
    const double left = tc > ta ? (c - a) / (tc - ta) : 0, right = td > tb ? (d - b) / (td - tb) : 0;
    const double u = (t - tb) / w, u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * b + (u3 - 2 * u2 + u) * w * left + (3 * u2 - 2 * u3) * c + (u3 - u2) * w * right;
}

/* The outlines as the recipe gives them. */
struct Stations {
    std::vector<double>  at;
    std::vector<Outline> outlines;
    std::vector<bool>    corner;      /* per outline point; the last station decides */
};

bool read_outline(const Json &station, Stations *all, std::string *err) {
    const Json *list = station.get("outline");
    if (!list || list->size() < 3) return fail(err, "a hull station needs an \"outline\" of at least three points");
    if (!all->outlines.empty() && list->size() != all->outlines[0].size())
        return fail(err, "all outlines of a hull have the same number of points");
    all->corner.assign(list->size(), false);
    Outline outline;
    for (size_t i = 0; i < list->size(); ++i) {
        const Json &p = *list->at(i);
        if (p.size() < 2) return fail(err, "an outline point is [a, b] or [a, b, 1] for a corner");
        outline.push_back({ p.at(0)->num(), p.at(1)->num() });
        all->corner[i] = p.size() > 2 && p.at(2)->num() > 0;
    }
    all->outlines.push_back(outline);
    return true;
}

bool read_stations(const Json *list, Stations *all, std::string *err) {
    if (!list || list->size() < 2) return fail(err, "a hull needs at least two \"stations\"");
    for (size_t i = 0; i < list->size(); ++i) {
        const double at = number(*list->at(i), "at", 0);
        if (i && at <= all->at.back()) return fail(err, "the stations of a hull go from low to high \"at\"");
        all->at.push_back(at);
        if (!read_outline(*list->at(i), all, err)) return false;
    }
    return true;
}

/* The outline at `z`, point by point along the length. */
Outline between(const Stations &s, double z) {
    const size_t last = s.at.size() - 1;
    size_t k = 0;
    while (k + 1 < last && z > s.at[k + 1]) ++k;
    const size_t before = k ? k - 1 : 0, after = std::min(last, k + 2);
    const auto at = [&](double OutlinePoint::*c, size_t i) {
        return curve(s.outlines[before][i].*c, s.outlines[k][i].*c, s.outlines[k + 1][i].*c, s.outlines[after][i].*c,
                     s.at[before], s.at[k], s.at[k + 1], s.at[after], z);
    };
    Outline out(s.outlines[0].size());
    for (size_t i = 0; i < out.size(); ++i) out[i] = { at(&OutlinePoint::a, i), at(&OutlinePoint::b, i) };
    return out;
}

double gap(const OutlinePoint &p, const OutlinePoint &q) { return std::hypot(q.a - p.a, q.b - p.b); }

/* A curve through the points. It breaks at a corner; a half outline runs
 * straight into its mirror image. */
Outline smoothed(const Outline &points, const std::vector<bool> &corner, bool half) {
    const size_t n = points.size(), pieces = half ? n - 1 : n;
    Outline fine;
    for (size_t i = 0; i < pieces; ++i) {
        const size_t j = (i + 1) % n;
        const OutlinePoint b = points[i], c = points[j];
        OutlinePoint a = points[(i + n - 1) % n], d = points[(j + 1) % n];
        if (half && i == 0) a = { -c.a, c.b };
        if (half && i + 1 == pieces) d = { -b.a, b.b };
        if (corner[i]) a = b;
        if (corner[j]) d = c;
        const double from = -gap(a, b), to = gap(b, c), after = to + gap(c, d);
        for (int k = 0; k < kCurveSteps; ++k) {
            const double t = to * k / kCurveSteps;
            fine.push_back({ curve(a.a, b.a, c.a, d.a, from, 0, to, after, t), curve(a.b, b.b, c.b, d.b, from, 0, to, after, t) });
        }
    }
    if (half) fine.push_back(points.back());
    return fine;
}

} // namespace

bool Hull::read(const Json &spec, Hull &out, std::string *err) {
    out.axis_ = axis_of(text(spec, "axis", "z"));
    out.half_ = flag(spec, "half", false);
    out.inflate_ = number(spec, "inflate", 0);
    if (out.axis_ < 0) return fail(err, "a hull's \"axis\" is x, y or z");
    Stations stations;
    if (!read_stations(spec.get("stations"), &stations, err)) return false;
    out.from_ = stations.at.front();
    out.to_ = stations.at.back();
    const size_t count = std::min(kMaxSlices, std::max<size_t>(2, size_t((out.to_ - out.from_) / kSliceStep) + 1));
    for (size_t i = 0; i < count; ++i) {
        const double z = out.from_ + (out.to_ - out.from_) * i / (count - 1);
        out.slices_.push_back(smoothed(between(stations, z), stations.corner, out.half_));
    }
    out.bounds(&out.lo_, &out.hi_);
    return true;
}

double Hull::box_distance(V3 p) const {
    return length(v3(std::max({ lo_.x - p.x, 0.0, p.x - hi_.x }), std::max({ lo_.y - p.y, 0.0, p.y - hi_.y }),
                     std::max({ lo_.z - p.z, 0.0, p.z - hi_.z })));
}

void Hull::split(V3 p, OutlinePoint *flat, double *along) const {
    *flat = axis_ == 0 ? OutlinePoint{ p.z, p.y } : axis_ == 1 ? OutlinePoint{ p.x, p.z } : OutlinePoint{ p.x, p.y };
    *along = axis_ == 0 ? p.x : axis_ == 1 ? p.y : p.z;
    if (half_) flat->a = std::fabs(flat->a);
}

/* Signed distance to the outline at `along`, measured within its plane. */
double Hull::outline_distance(OutlinePoint p, double along) const {
    const double where = std::max(0.0, std::min(1.0, (along - from_) / (to_ - from_))) * (slices_.size() - 1);
    const size_t s = std::min(slices_.size() - 2, size_t(where));
    const double t = where - s;
    const Outline &low = slices_[s], &high = slices_[s + 1];
    const auto point = [&](size_t i) {
        return OutlinePoint{ low[i].a + (high[i].a - low[i].a) * t, low[i].b + (high[i].b - low[i].b) * t };
    };
    const size_t n = low.size();
    double nearest = 1e30;
    bool inside = false;
    OutlinePoint from = point(n - 1);
    for (size_t i = 0; i < n; ++i) {
        const OutlinePoint to = point(i);
        if ((from.b > p.b) != (to.b > p.b) && p.a < (to.a - from.a) * (p.b - from.b) / (to.b - from.b) + from.a) inside = !inside;
        /* the line that closes a half outline lies inside the body, it is no surface */
        if (i || !half_) {
            const double ea = to.a - from.a, eb = to.b - from.b, l2 = ea * ea + eb * eb;
            const double u = l2 > 0 ? std::max(0.0, std::min(1.0, ((p.a - from.a) * ea + (p.b - from.b) * eb) / l2)) : 0;
            const double da = p.a - from.a - u * ea, db = p.b - from.b - u * eb;
            nearest = std::min(nearest, da * da + db * db);
        }
        from = to;
    }
    return inside ? -std::sqrt(nearest) : std::sqrt(nearest);
}

double Hull::distance(V3 p) const {
    /* beyond this nobody asks for exact numbers, the mesher only skips ahead */
    const double kNear = 0.25, step = 0.004;
    OutlinePoint flat;
    double along;
    split(p, &flat, &along);
    double d = outline_distance(flat, along);
    if (std::fabs(d) < kNear) {
        /* where the outline grows quickly the surface is closer than the plane says */
        const double slope = (outline_distance(flat, along + step) - outline_distance(flat, along - step)) / (2 * step);
        d /= std::sqrt(1 + slope * slope);
    }
    const double beyond = std::max(from_ - along, along - to_);
    d = beyond > 0 ? std::hypot(std::max(d, 0.0), beyond) : std::max(d, beyond);
    return d - inflate_;
}

void Hull::bounds(V3 *lo, V3 *hi) const {
    OutlinePoint low{ 1e30, 1e30 }, high{ -1e30, -1e30 };
    for (const Outline &slice : slices_)
        for (const OutlinePoint &p : slice) {
            low = { std::min(low.a, half_ ? -p.a : p.a), std::min(low.b, p.b) };
            high = { std::max(high.a, p.a), std::max(high.b, p.b) };
        }
    const auto join = [this](double a, double b, double along) {
        return axis_ == 0 ? v3(along, b, a) : axis_ == 1 ? v3(a, along, b) : v3(a, b, along);
    };
    const V3 grow = v3(inflate_, inflate_, inflate_);
    *lo = sub(join(low.a, low.b, from_), grow);
    *hi = add(join(high.a, high.b, to_), grow);
}

} // namespace daimodel
